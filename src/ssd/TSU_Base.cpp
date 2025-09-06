#include "TSU_Base.h"
#include "Device_Parameter_Set.h"
#include <string>

#define TRTOSTR(TR) (TR->Type == Transaction_Type::READ ? "Read, " : (TR->Type == Transaction_Type::WRITE ? "Write, " : (TR->Type == Transaction_Type::ERASE ? "Erase, " : "UnknownType, ")))

namespace SSD_Components {
TSU_Base *TSU_Base::_my_instance = NULL;

TSU_Base::TSU_Base(const sim_object_id_type &id, FTL *ftl, NVM_PHY_ONFI_NVDDR2 *NVMController, Flash_Scheduling_Type Type, unsigned int ChannelCount,
                   unsigned int chip_no_per_channel, unsigned int DieNoPerChip, unsigned int PlaneNoPerDie, bool EraseSuspensionEnabled,
                   bool ProgramSuspensionEnabled, sim_time_type WriteReasonableSuspensionTimeForRead, sim_time_type EraseReasonableSuspensionTimeForRead,
                   sim_time_type EraseReasonableSuspensionTimeForWrite, bool IRA_Command_Combination, bool QuickTransfer)
    : Sim_Object(id), ftl(ftl), _NVMController(NVMController), type(Type), channel_count(ChannelCount), chip_no_per_channel(chip_no_per_channel),
      die_no_per_chip(DieNoPerChip), plane_no_per_die(PlaneNoPerDie), eraseSuspensionEnabled(EraseSuspensionEnabled),
      programSuspensionEnabled(ProgramSuspensionEnabled), writeReasonableSuspensionTimeForRead(WriteReasonableSuspensionTimeForRead),
      eraseReasonableSuspensionTimeForRead(EraseReasonableSuspensionTimeForRead), eraseReasonableSuspensionTimeForWrite(EraseReasonableSuspensionTimeForWrite),
      opened_scheduling_reqs(0), RLVA(IRA_Command_Combination), RC(QuickTransfer) {
    _my_instance = this;
    Round_robin_turn_of_channel = new flash_chip_ID_type[channel_count];
    for (unsigned int channelID = 0; channelID < channel_count; channelID++) {
        Round_robin_turn_of_channel[channelID] = 0;
    }

    LowPageFirst = Device_Parameter_Set::LowPageFirst;
    memset(ParaCommandsNr, 0, sizeof(ParaCommandsNr));
    memset(NumOfIMPCommandType, 0, sizeof(NumOfIMPCommandType));
    memset(IdletimeOfIMPCommandType, 0, sizeof(IdletimeOfIMPCommandType));

    if (die_no_per_chip != 1) {
        ERRO("To support plane-level transaction queues, multi-die mode in one chip is not supported!");
    }

    asyncIMP = Device_Parameter_Set::AsyncIMP;
    AIMP_Read_Transaction_OnPlane_Indicator = new int ***[channel_count];
    AIMP_Read_Transaction_OnPlane_Expected_Finish_Time = new sim_time_type ***[channel_count];
    for (unsigned int channelID = 0; channelID < channel_count; channelID++) {
        AIMP_Read_Transaction_OnPlane_Indicator[channelID] = new int **[chip_no_per_channel];
        AIMP_Read_Transaction_OnPlane_Expected_Finish_Time[channelID] = new sim_time_type **[chip_no_per_channel];
        for (unsigned int chipID = 0; chipID < chip_no_per_channel; chipID++) {
            AIMP_Read_Transaction_OnPlane_Indicator[channelID][chipID] = new int *[die_no_per_chip];
            AIMP_Read_Transaction_OnPlane_Expected_Finish_Time[channelID][chipID] = new sim_time_type *[die_no_per_chip];
            for (unsigned int dieID = 0; dieID < die_no_per_chip; dieID++) {
                AIMP_Read_Transaction_OnPlane_Indicator[channelID][chipID][dieID] = new int[plane_no_per_die];
                AIMP_Read_Transaction_OnPlane_Expected_Finish_Time[channelID][chipID][dieID] = new sim_time_type[plane_no_per_die];
                for (unsigned int planeID = 0; planeID < plane_no_per_die; planeID++) {
                    AIMP_Read_Transaction_OnPlane_Indicator[channelID][chipID][dieID][planeID] = false;
                    AIMP_Read_Transaction_OnPlane_Expected_Finish_Time[channelID][chipID][dieID][planeID] = 0;
                }
            }
        }
    }

    AIMP_Write_Erase_Transaction_OnDie_Counter = new int **[channel_count];
    for (unsigned int channelID = 0; channelID < channel_count; channelID++) {
        AIMP_Write_Erase_Transaction_OnDie_Counter[channelID] = new int *[chip_no_per_channel];
        for (unsigned int chipID = 0; chipID < chip_no_per_channel; chipID++) {
            AIMP_Write_Erase_Transaction_OnDie_Counter[channelID][chipID] = new int[die_no_per_chip];
            for (unsigned int dieID = 0; dieID < die_no_per_chip; dieID++) {
                AIMP_Write_Erase_Transaction_OnDie_Counter[channelID][chipID][dieID] = 0;
            }
        }
    }
}

TSU_Base::~TSU_Base() {
    delete[] Round_robin_turn_of_channel;
    std::cout << "Total Time: " << total_read_time << std::endl;
    std::cout << "Waste Time: " << underutilized_read_time << std::endl;
    std::cout << "CommandParallelismNr ";
    for (int i = 1; i < sizeof(ParaCommandsNr) / sizeof(ParaCommandsNr[0]); i++) {
        if (ParaCommandsNr[i] == 0) break;
        std::cout << ParaCommandsNr[i] << " ";
    }
    std::cout << std::endl;
}

void TSU_Base::Setup_triggers() {
    Sim_Object::Setup_triggers();
    _NVMController->ConnectToTransactionServicedSignal(handle_transaction_serviced_signal_from_PHY);
    _NVMController->ConnectToChannelIdleSignal(handle_channel_idle_signal);
    _NVMController->ConnectToChipIdleSignal(handle_chip_idle_signal);
}

void TSU_Base::handle_transaction_serviced_signal_from_PHY(NVM_Transaction_Flash *transaction) {
    // Failed transactions should not be handled
    if (transaction->failure) {
        _my_instance->Process_Transaction_Failure(transaction);
        return;
    }

    bool use_asynchronous_independent_read = _my_instance->asyncIMP && transaction->Type == Transaction_Type::READ;
    bool use_asynchronous_independent_write_or_erase = _my_instance->asyncIMP && (transaction->Type == Transaction_Type::WRITE || transaction->Type == Transaction_Type::ERASE);
    if (use_asynchronous_independent_read) {
        if (transaction->serv_src == SERVICE_SOURCE::FLASH) {
            // Only clear busy flag for those transactions actually issued to the planes.
            _my_instance->AIMP_Read_Transaction_OnPlane_Indicator[transaction->Address.ChannelID][transaction->Address.ChipID][transaction->Address.DieID][transaction->Address.PlaneID]--;
            _my_instance->AIMP_Read_Transaction_OnPlane_Expected_Finish_Time[transaction->Address.ChannelID][transaction->Address.ChipID][transaction->Address.DieID][transaction->Address.PlaneID] = 0;
        }
    } else if (use_asynchronous_independent_write_or_erase && transaction->serv_src == SERVICE_SOURCE::FLASH) {
        _my_instance->AIMP_Write_Erase_Transaction_OnDie_Counter[transaction->Address.ChannelID][transaction->Address.ChipID][transaction->Address.DieID]--;
        if (_my_instance->AIMP_Write_Erase_Transaction_OnDie_Counter[transaction->Address.ChannelID][transaction->Address.ChipID][transaction->Address.DieID] < 0) {
            INFO(transaction->Address.ChannelID << " " << transaction->Address.ChipID << " " << transaction->Address.DieID << " " << _my_instance->AIMP_Write_Erase_Transaction_OnDie_Counter[transaction->Address.ChannelID][transaction->Address.ChipID][transaction->Address.DieID]);
            ERRO("_my_instance->AIMP_Write_Erase_Transaction_OnDie_Counter < 0");
        }
    }

    if (transaction->Source == Transaction_Source_Type::REPAIR) {
        NVM_Transaction_Flash_Repair_RD *repair_rd = (NVM_Transaction_Flash_Repair_RD *)(transaction);
        auto &wait_repair_txns = repair_rd->source_transaction_torepair->wait_repair_read_transactions;
        wait_repair_txns.erase(std::remove(wait_repair_txns.begin(), wait_repair_txns.end(), repair_rd), wait_repair_txns.end());

        // INFO("REPAIR TIME Since ISSUE: " << Simulator->Time() - repair_rd->Issue_time - repair_rd->STAT_transfer_time << " Transfer " << repair_rd->STAT_transfer_time);
        if (wait_repair_txns.size() == 0) {
            int rainGroupID = _my_instance->ftl->PlaneID_To_RAIN_GroupID[repair_rd->Address.ChannelID][repair_rd->Address.ChipID][repair_rd->Address.DieID][repair_rd->Address.PlaneID];
            _my_instance->_NVMController->ImmidiatelyServiceTransaction(repair_rd->source_transaction_torepair);
            _my_instance->serviced_recs_cnt++;
        }
    }
}

void TSU_Base::handle_channel_idle_signal(flash_channel_ID_type channelID) {
    for (unsigned int i = 0; i < _my_instance->chip_no_per_channel; i++) {
        // The TSU does not check if the chip is idle or not since it is
        // possible to suspend a busy chip and issue a new command
        _my_instance->process_chip_requests(_my_instance->_NVMController->Get_chip(channelID, _my_instance->Round_robin_turn_of_channel[channelID]));
        _my_instance->Round_robin_turn_of_channel[channelID] =
            (flash_chip_ID_type)(_my_instance->Round_robin_turn_of_channel[channelID] + 1) % _my_instance->chip_no_per_channel;

        // A transaction has been started, so TSU should stop searching for
        // another chip
        if (_my_instance->_NVMController->Get_channel_status(channelID) == BusChannelStatus::BUSY) {
            break;
        }
    }
}

void TSU_Base::handle_chip_idle_signal(NVM::FlashMemory::Flash_Chip *chip) {
    if (_my_instance->_NVMController->Get_channel_status(chip->ChannelID) == BusChannelStatus::IDLE) {
        _my_instance->process_chip_requests(chip);
    }
}

void TSU_Base::Report_results_in_XML(std::string name_prefix, Utils::XmlWriter &xmlwriter) {
    std::string tmp = name_prefix + ".Base";
    xmlwriter.Write_open_tag(tmp);

    std::string attr = "Name";
    std::string val = ID();
    xmlwriter.Write_attribute_string(attr, val);

    attr = "PageTypeReadAccessCount";
    val = "";
    for (int i = 0; i < static_cast<int>(Device_Parameter_Set::Flash_Parameters.Flash_Technology); i++) {
        val += std::to_string(PageTypeAccessCounter[i]) + ";";
    }
    xmlwriter.Write_attribute_string(attr, val);

    attr = "NumOfIMPCommandType";
    val = "";
    for (int i = 0; i < static_cast<int>(Device_Parameter_Set::Flash_Parameters.Flash_Technology); i++) {
        val += std::to_string(NumOfIMPCommandType[i]) + ";";
    }
    xmlwriter.Write_attribute_string(attr, val);

    attr = "IdletimeOfIMPCommandType";
    val = "";
    for (int i = 0; i < static_cast<int>(Device_Parameter_Set::Flash_Parameters.Flash_Technology); i++) {
        val += std::to_string(IdletimeOfIMPCommandType[i]) + ";";
    }
    xmlwriter.Write_attribute_string(attr, val);

    xmlwriter.Write_close_tag();
}

bool TSU_Base::issue_command_to_chip(Flash_Transaction_Queue *sourceQueue1, Flash_Transaction_Queue *sourceQueue2, Transaction_Type transactionType, bool suspensionRequired)
{
    flash_die_ID_type dieID = 0;
    unsigned int planeVector = 0;

    for (unsigned int i = 0; i < die_no_per_chip; i++) {
        transaction_dispatch_slots.clear();
        planeVector = 0;

        std::vector<std::pair<Flash_Transaction_Queue *, Flash_Transaction_Queue::iterator>> transaction_slots(Device_Parameter_Set::Flash_Parameters.Plane_No_Per_Die, std::make_pair(nullptr, sourceQueue1->end()));

        int channelID = 0, chipID = 0;
        for (int plane_id = 0; plane_id < plane_no_per_die; plane_id++) {
            if (sourceQueue1[plane_id].size()) {
                channelID = sourceQueue1[plane_id].front().transaction_->Address.ChannelID;
                chipID = sourceQueue1[plane_id].front().transaction_->Address.ChipID;
                break;
            }
        }

        bool use_asynchronous_independent_read = asyncIMP && transactionType == Transaction_Type::READ;

        if (use_asynchronous_independent_read) {
            for (int plane_id = 0; plane_id < plane_no_per_die; plane_id++) {
                if (sourceQueue1[plane_id].size() == 0) continue;
                // If the target plane is occupied by another read transaction, then skip to next candidate.
                if (AIMP_Read_Transaction_OnPlane_Indicator[channelID][chipID][dieID][plane_id] > 0) {
                    // if (sourceQueue1[plane_id].front().transaction_->Source == Transaction_Source_Type::REPAIR) {
                    //     ERRO("AIMP REPAIR Read TX Not SENT: " << channelID << " " << chipID << " " << dieID << " " << plane_id << " ALREADY OCCUPIED WITH READ");
                    // }
                    continue;
                }
                if (AIMP_Write_Erase_Transaction_OnDie_Counter[channelID][chipID][dieID] > 0) {
                    if (sourceQueue1[plane_id].front().transaction_->Source == Transaction_Source_Type::REPAIR) INFO("AIMP Read TX Not SENT: " << channelID << " " << chipID << " " << dieID << " " << plane_id << " ALREADY OCCUPIED WITH WRITE");
                    continue;
                }

                sourceQueue1[plane_id].front().transaction_->serv_src = SERVICE_SOURCE::FLASH;
                if (sourceQueue1[plane_id].front().transaction_->Source == Transaction_Source_Type::REPAIR) {
                    NVM_Transaction_Flash_Repair_RD *repair_rd = (NVM_Transaction_Flash_Repair_RD *)sourceQueue1[plane_id].front().transaction_;
                    repair_rd->source_transaction_torepair->exec_started_repair_txn_counter++;
                }
                transaction_dispatch_slots.push_back(sourceQueue1[plane_id].front().transaction_);
                RemoveTransactionFromQueue((*sourceQueue1[plane_id].begin()).transaction_);

                AIMP_Read_Transaction_OnPlane_Indicator[channelID][chipID][dieID][plane_id]++;
                AIMP_Read_Transaction_OnPlane_Expected_Finish_Time[channelID][chipID][dieID][plane_id] = Simulator->Time() + _NVMController->Get_chip(channelID, chipID)->Get_command_execution_latency(CMD_READ_PAGE, transaction_dispatch_slots.back()->Address.PageID);
                break;
            }
        } else {
            if (!RLVA) {
                Select_Transactions_For_Multiplane_NoRLV(sourceQueue1, planeVector, dieID, transactionType, transaction_slots);
                if (sourceQueue2) Select_Transactions_For_Multiplane_NoRLV(sourceQueue2, planeVector, dieID, transactionType, transaction_slots);
            } else {
                Select_Transactions_For_Multiplane(sourceQueue1, planeVector, dieID, transactionType, transaction_slots);
                if (sourceQueue2) Select_Transactions_For_Multiplane(sourceQueue2, planeVector, dieID, transactionType, transaction_slots);
            }
            for (auto &slot : transaction_slots) {
                if (slot.first != nullptr) {
                    ((*slot.second).transaction_)->serv_src = SERVICE_SOURCE::FLASH;
                    ((*slot.second).transaction_)->SuspendRequired = suspensionRequired;
                    transaction_dispatch_slots.push_back((*slot.second).transaction_);
                    slot.first->remove(slot.second);
                }
            }
            // if (transactionType == Transaction_Type::READ) INFO(" S: " << transaction_dispatch_slots.size());
        }

        if (transaction_dispatch_slots.size() > 0) {
            auto chip = _NVMController->Get_chip(0, 0);
            uint64_t max_lat = 0, idletime = 0;
            for (auto &tr : transaction_dispatch_slots) {
                max_lat = std::max(max_lat, chip->Get_command_execution_latency(CMD_READ_PAGE, tr->Address.PageID));
            }
            for (auto &tr : transaction_dispatch_slots) {
                total_read_time += max_lat;
                uint64_t gap = max_lat - chip->Get_command_execution_latency(CMD_READ_PAGE, tr->Address.PageID);
                underutilized_read_time += gap;
                idletime += gap;
            }

            if (transactionType == Transaction_Type::READ) {
                for (auto &transaction : transaction_dispatch_slots) {
                    NVM::FlashMemory::Physical_Page_Address pageaddr = transaction->Address;
                    pageaddr.SubpageID = 0;
                    PPA_type page_ppa = _my_instance->ftl->Address_Mapping_Unit->Convert_address_to_ppa(pageaddr);
                    if (_my_instance->read_access_merge_pool.find(page_ppa) != _my_instance->read_access_merge_pool.end()) {
                        if (_my_instance->read_access_merge_pool.at(page_ppa) == transaction) {
                            _my_instance->read_access_merge_pool.erase(page_ppa);
                        }
                    }
                    // read transactions are actually issued to the planes.
                    transaction->real_transfer_bytes = (Device_Parameter_Set::Flash_Parameters.Page_Capacity + Device_Parameter_Set::Flash_Parameters.Page_Metadat_Capacity) / Device_Parameter_Set::SubpagesPerPage;
                }
            } else if (transactionType == Transaction_Type::WRITE) {                
                for (auto &transaction : transaction_dispatch_slots) {
                    if (Device_Parameter_Set::FLASH_MPWB) {
                        assert(transaction_dispatch_slots.size() == 1);
                        // MPWB write issues one transaction but the transaction carries the buffered data.
                        transaction->real_transfer_bytes = plane_no_per_die * (Device_Parameter_Set::Flash_Parameters.Page_Capacity + Device_Parameter_Set::Flash_Parameters.Page_Metadat_Capacity);
                    } else {
                        assert(false); // FLASH_MPWB is mandatory. Otherwise unexpected behaviours may occur.
                        transaction->real_transfer_bytes = Device_Parameter_Set::Flash_Parameters.Page_Capacity / Device_Parameter_Set::SubpagesPerPage;
                    }
                }
            }

            if (use_asynchronous_independent_read) {
                _NVMController->Send_AIMP_command_to_chip(transaction_dispatch_slots);
            } else {
                if (asyncIMP) {
                    AIMP_Write_Erase_Transaction_OnDie_Counter[channelID][chipID][dieID] += transaction_dispatch_slots.size();
                    if (AIMP_Write_Erase_Transaction_OnDie_Counter[channelID][chipID][dieID] < 0) {
                        INFO(channelID << " " << chipID << " " << dieID << " " << AIMP_Write_Erase_Transaction_OnDie_Counter[channelID][chipID][dieID]);
                        ERRO("AIMP_Write_Erase_Transaction_OnDie_Counter < 0");
                    }
                }
                auto target_chip = _NVMController->Get_chip(channelID, chipID);
                bool queue_cache_command = (target_chip->CB_TXNS > 0 || target_chip->PB_TXNS > 0);
                _NVMController->Send_command_to_chip(transaction_dispatch_slots, queue_cache_command, false);
            }
            if (transactionType == Transaction_Type::READ) {
                ParaCommandsNr[transaction_dispatch_slots.size()]++;
                int type = 0;
                for (const NVM_Transaction_Flash *t : transaction_dispatch_slots) {
                    type = std::max(type, NVM::FlashMemory::Flash_Chip::GetPageType(t->Address.PageID));
                }
                NumOfIMPCommandType[type]++;
                IdletimeOfIMPCommandType[type] += idletime;
            }
            transaction_dispatch_slots.clear();
            dieID = (dieID + 1) % die_no_per_chip;
            return true;

            // Submit Parity Transactions To Flash Chip.
        } else {
            transaction_dispatch_slots.clear();
            dieID = (dieID + 1) % die_no_per_chip;
            return false;
        }
    }

    return false;
}

inline bool Is_SOML_Compatible_Transaction(NVM_Transaction_Flash *transaction, std::vector<std::pair<SSD_Components::Flash_Transaction_Queue *, SSD_Components::Flash_Transaction_Queue::iterator>> &slots)
{
    bool feasible = true;
    if (Device_Parameter_Set::SOML) {
        int block_decoder = transaction->Address.BlockID % Device_Parameter_Set::SOML;
        int staPlaneID = transaction->Address.PlaneID - transaction->Address.PlaneID % Device_Parameter_Set::SOML;
        for (int idx = staPlaneID; idx < staPlaneID + Device_Parameter_Set::SOML; idx++) {
            if (idx == transaction->Address.PlaneID || slots[idx].first == NULL)
                continue;
            int transaction_block_decoder = (*slots[idx].second).transaction_->Address.BlockID % Device_Parameter_Set::SOML;
            if (block_decoder == transaction_block_decoder) {
                feasible = false;
                break;
            }
        }
    }

    if (feasible == false) {
        // Last Chance: Check for identical pages when running multiplane command
        feasible = true;
        for (int idx = 0; idx < slots.size(); idx++) {
            if (idx == transaction->Address.PlaneID || slots[idx].first == NULL)
                continue;
            if ((*slots[idx].second).transaction_->Address.BlockID != transaction->Address.BlockID || (*slots[idx].second).transaction_->Address.PageID != transaction->Address.PageID) {
                feasible = false;
                break;
            }
        }
    }

    return feasible;
}

sim_time_type EstimateIdle(std::vector<sim_time_type> &readtime) {
    sim_time_type m = 0, idle = 0;
    for (auto t : readtime) {
        if (m < t) m = t;
    }
    for (auto t : readtime) {
        idle += m - t;
    }
    return idle;
}

/* This function is for TSU with plane-level queues. */
void TSU_Base::Select_Transactions_For_Multiplane(Flash_Transaction_Queue *sourceQueue, unsigned int &planeVector, flash_die_ID_type dieID, Transaction_Type transactionType, std::vector<std::pair<Flash_Transaction_Queue *, Flash_Transaction_Queue::iterator>> &transaction_slots)
{
    bool readIMP = (IMP && transactionType == Transaction_Type::READ);
    NVM::FlashMemory::Flash_Chip *chip = _NVMController->Get_chip(0, 0);

    std::vector<Flash_Transaction_Queue::iterator> heads;
    for (int p = 0; p < plane_no_per_die; p++) heads.push_back(sourceQueue[p].begin());

    while (true) {
        // To implement AIMP, we use a plane-level queue.
        // Under IMP, we find next txn based on issue time to emulate chip-level queue.
        int pID = -1;
        for (int p = 0; p < plane_no_per_die; p++) {
            if (heads[p] == sourceQueue[p].end()) continue;
            if (pID == -1) {
                pID = p;
                continue;
            }

            if ((*heads[p]).transaction_->Issue_time < (*heads[pID]).transaction_->Issue_time) {
                pID = p;
            }
        }

        if (pID == -1) {
            // Scan queue over.
            return;
        }

        if (!readIMP && ((planeVector & (1 << pID)) == 0)) {
            flash_page_ID_type pageID = (*heads[pID]).transaction_->Address.PageID;
            bool identical_pages = true;
            for (int p = 0; p < plane_no_per_die; p++) {
                if (transaction_slots[p].first != nullptr && pageID != (*transaction_slots[p].second).transaction_->Address.PageID) {
                    identical_pages = false;
                    break;
                }
            }
            if (identical_pages) {
                transaction_slots[pID] = std::make_pair(&sourceQueue[pID], heads[pID]);
                planeVector |= 1 << pID;
            }
        } else if (readIMP && ((planeVector & (1 << pID)) == 0)) {
            transaction_slots[pID] = std::make_pair(&sourceQueue[pID], heads[pID]);
            planeVector |= 1 << pID;
        } else if (readIMP && RLVA) {
            // estimates idle time.
            std::vector<sim_time_type> readtimeA, readtimeB;
            for (int p = 0; p < plane_no_per_die; p++) {
                if (transaction_slots[p].first != nullptr) {
                    readtimeA.push_back(chip->Get_command_execution_latency(CMD_READ_PAGE, (*transaction_slots[p].second).transaction_->Address.PageID));
                } else {
                    readtimeA.push_back(0);
                }
                if (p == pID) {
                    readtimeB.push_back(chip->Get_command_execution_latency(CMD_READ_PAGE, (*heads[pID]).transaction_->Address.PageID));
                } else if (transaction_slots[p].first != nullptr) {
                    readtimeB.push_back(chip->Get_command_execution_latency(CMD_READ_PAGE, (*transaction_slots[p].second).transaction_->Address.PageID));
                } else {
                    readtimeB.push_back(0);
                }
            }
            if (EstimateIdle(readtimeA) > EstimateIdle(readtimeB)) {
                transaction_slots[pID] = std::make_pair(&sourceQueue[pID], heads[pID]);
                planeVector |= 1 << pID;
                // INFO(EstimateIdle(readtimeA) << " " << EstimateIdle(readtimeB));
            }
        }

        if (transactionType == Transaction_Type::WRITE && Device_Parameter_Set::FLASH_MPWB) {
            // a write carries a plane_no * subpages_per_page data.
            assert(transaction_slots[pID].first != nullptr);
            return;
        }

        heads[pID] = std::next(heads[pID]);
    }

    return;
}

void TSU_Base::Select_Transactions_For_Multiplane_NoRLV(Flash_Transaction_Queue *sourceQueue, unsigned int &planeVector, flash_die_ID_type dieID, Transaction_Type transactionType, std::vector<std::pair<Flash_Transaction_Queue *, Flash_Transaction_Queue::iterator>> &transaction_slots)
{
    bool readIMP = (IMP && transactionType == Transaction_Type::READ);
    for (int p = 0; p < plane_no_per_die; p++) {
        if (planeVector & (1 << p)) continue; // slot is taken.
        if (readIMP && sourceQueue[p].size()) {
            // independent read.
            transaction_slots[p] = std::make_pair(&sourceQueue[p], sourceQueue[p].begin());
            planeVector |= 1 << p;
        } else if (!readIMP && sourceQueue[p].size()) {
            // normal multi-plane, pages are at identical offsets.
            flash_page_ID_type pageID = (*sourceQueue[p].begin()).transaction_->Address.PageID;
            bool identical_pages = true;
            for (int p = 0; p < plane_no_per_die; p++) {
                if (transaction_slots[p].first != nullptr && pageID != (*transaction_slots[p].second).transaction_->Address.PageID) {
                    identical_pages = false;
                    break;
                }
            }
            if (identical_pages) {
                transaction_slots[p] = std::make_pair(&sourceQueue[p], sourceQueue[p].begin());
                planeVector |= 1 << p;
            }
        }
    }
}

void TSU_Base::Start_simulation()
{
}

void TSU_Base::Execute_simulator_event(MQSimEngine::Sim_Event* ev)
{
}
} // namespace SSD_Components
