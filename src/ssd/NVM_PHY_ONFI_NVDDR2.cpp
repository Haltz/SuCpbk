#include <stdexcept>
#include <algorithm>

#include "../sim/Engine.h"
#include "NVM_PHY_ONFI_NVDDR2.h"
#include "Stats.h"
#include "Device_Parameter_Set.h"

namespace SSD_Components {
	/*hack: using this style to emulate event/delegate*/
	NVM_PHY_ONFI_NVDDR2* NVM_PHY_ONFI_NVDDR2::_my_instance;

	NVM_PHY_ONFI_NVDDR2::NVM_PHY_ONFI_NVDDR2(const sim_object_id_type& id, ONFI_Channel_NVDDR2** channels,
		unsigned int ChannelCount, unsigned int chip_no_per_channel, unsigned int DieNoPerChip, unsigned int PlaneNoPerDie)
		: NVM_PHY_ONFI(id, ChannelCount, chip_no_per_channel, DieNoPerChip, PlaneNoPerDie), channels(channels)
	{
		WaitingReadTX = new Flash_Transaction_Queue[channel_count];
		WaitingGCRead_TX = new Flash_Transaction_Queue[channel_count];
		WaitingMappingRead_TX = new Flash_Transaction_Queue[channel_count];
		WaitingCopybackWrites = new std::list<DieBookKeepingEntry*>[channel_count];
		WaitingCopybackReads = new std::list<DieBookKeepingEntry*>[channel_count];
		bookKeepingTable = new ChipBookKeepingEntry*[channel_count];
		for (unsigned int channelID = 0; channelID < channel_count; channelID++) {
			bookKeepingTable[channelID] = new ChipBookKeepingEntry[chip_no_per_channel];
			for (unsigned int chipID = 0; chipID < chip_no_per_channel; chipID++) {
				bookKeepingTable[channelID][chipID].Expected_command_exec_finish_time = TSTART; 
				bookKeepingTable[channelID][chipID].Last_transfer_finish_time = TSTART;
				bookKeepingTable[channelID][chipID].Die_book_keeping_records = new DieBookKeepingEntry[DieNoPerChip];
				bookKeepingTable[channelID][chipID].Status = ChipStatus::IDLE;
				bookKeepingTable[channelID][chipID].HasSuspend = false;
				bookKeepingTable[channelID][chipID].WaitingReadTXCount = 0;
				bookKeepingTable[channelID][chipID].No_of_active_dies = 0;
				for (unsigned int dieID = 0; dieID < DieNoPerChip; dieID++) {
					bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].ActiveCommand = NULL;
					bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].ActiveTransactions.clear();
					bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].SuspendedCommand = NULL;
					bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].SuspendedTransactions.clear();
					bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].Free = true;
					bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].Suspended = false;
					bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].DieInterleavedTime = INVALID_TIME;
					bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].Expected_finish_time = INVALID_TIME;
					bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].RemainingExecTime = INVALID_TIME;
					bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].pbkes_in_AIMP = new PlaneBookKeepingEntryInAIMP[plane_no_per_die];
					bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].ChannelID = channelID;
					bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].ChipID = chipID;
					bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].DieID = dieID;
					for (unsigned int planeID = 0; planeID < plane_no_per_die; planeID++) {
						bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].pbkes_in_AIMP[planeID].ChannelID = channelID;
						bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].pbkes_in_AIMP[planeID].ChipID = chipID;
						bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].pbkes_in_AIMP[planeID].DieID = dieID;
						bookKeepingTable[channelID][chipID].Die_book_keeping_records[dieID].pbkes_in_AIMP[planeID].PlaneID = planeID;
					}
				}
			}
		}
		_my_instance = this;


		buffered_writes_count = new std::map<int, int>**[channel_count];
		for (unsigned int channelID = 0; channelID < channel_count; channelID++) {
			buffered_writes_count[channelID] = new std::map<int, int>*[chip_no_per_channel];
			for (unsigned int chipID = 0; chipID < chip_no_per_channel; chipID++) {
				buffered_writes_count[channelID][chipID] = new std::map<int, int>[DieNoPerChip];
				for (unsigned int dieID = 0; dieID < DieNoPerChip; dieID++) {
					buffered_writes_count[channelID][chipID][dieID].clear();
				}
			}
		}
	}

	NVM_PHY_ONFI_NVDDR2::~NVM_PHY_ONFI_NVDDR2()
	{
		delete WaitingReadTX;
		delete WaitingGCRead_TX;
		delete WaitingMappingRead_TX;
		delete WaitingCopybackWrites;
		for (unsigned int channelID = 0; channelID < channel_count; channelID++) {
			delete bookKeepingTable[channelID];
		}
		delete bookKeepingTable;

		for (unsigned int channelID = 0; channelID < channel_count; channelID++) {
			for (unsigned int chipID = 0; chipID < chip_no_per_channel; chipID++) {
				for (unsigned int dieID = 0; dieID < die_no_per_chip; dieID++) {
					buffered_writes_count[channelID][chipID][dieID].clear();
				}
				delete buffered_writes_count[channelID][chipID];
			}
			delete buffered_writes_count[channelID];
		}
		delete buffered_writes_count;
	}

	void NVM_PHY_ONFI_NVDDR2::Setup_triggers()
	{
		Sim_Object::Setup_triggers();
		for (unsigned int i = 0; i < channel_count; i++) {
			for (unsigned int j = 0; j < chip_no_per_channel; j++) {
				channels[i]->Chips[j]->Connect_to_chip_ready_signal(handle_ready_signal_from_chip);
			}
		}
	}

	void NVM_PHY_ONFI_NVDDR2::Validate_simulation_config()
	{
	}

	void NVM_PHY_ONFI_NVDDR2::Start_simulation()
	{
	}

	inline BusChannelStatus NVM_PHY_ONFI_NVDDR2::Get_channel_status(flash_channel_ID_type channelID)
	{
		return channels[channelID]->GetStatus();
	}

	inline NVM::FlashMemory::Flash_Chip* NVM_PHY_ONFI_NVDDR2::Get_chip(flash_channel_ID_type channelID, flash_chip_ID_type chipID)
	{
		return channels[channelID]->Chips[chipID];
	}

	NVM::FlashMemory::PageMetadata NVM_PHY_ONFI_NVDDR2::Get_metadata(NVM::FlashMemory::Physical_Page_Address addr)//A simplification to decrease the complexity of GC execution! The GC unit may need to know the metadata of a page to decide if a page is valid or invalid. 
	{
		return channels[addr.ChannelID]->Chips[addr.ChipID]->Get_metadata(addr);
	}

	void NVM_PHY_ONFI_NVDDR2::Set_metadata(NVM::FlashMemory::Physical_Page_Address addr, NVM::FlashMemory::PageMetadata meta)//A simplification to decrease the complexity of GC execution! The GC unit may need to know the metadata of a page to decide if a page is valid or invalid. 
	{
		channels[addr.ChannelID]->Chips[addr.ChipID]->Set_metadata(addr, meta);
	}

	inline bool NVM_PHY_ONFI_NVDDR2::HasSuspendedCommand(NVM::FlashMemory::Flash_Chip* chip)
	{
		return bookKeepingTable[chip->ChannelID][chip->ChipID].HasSuspend;
	}

	inline ChipStatus NVM_PHY_ONFI_NVDDR2::GetChipStatus(NVM::FlashMemory::Flash_Chip* chip)
	{
		return bookKeepingTable[chip->ChannelID][chip->ChipID].Status;
	}
	
	inline sim_time_type NVM_PHY_ONFI_NVDDR2::Expected_finish_time(NVM::FlashMemory::Flash_Chip* chip)
	{
		return bookKeepingTable[chip->ChannelID][chip->ChipID].Expected_command_exec_finish_time;
	}

	sim_time_type NVM_PHY_ONFI_NVDDR2::Expected_finish_time(NVM_Transaction_Flash* transaction)
	{
		return Expected_finish_time(channels[transaction->Address.ChannelID]->Chips[transaction->Address.ChipID]);
	}


	sim_time_type NVM_PHY_ONFI_NVDDR2::Expected_transfer_time(NVM_Transaction_Flash* transaction)
	{
		return NVDDR2DataInTransferTime(transaction->real_transfer_bytes);
	}

	NVM_Transaction_Flash* NVM_PHY_ONFI_NVDDR2::Is_chip_busy_with_stream(NVM_Transaction_Flash* transaction)
	{
		ChipBookKeepingEntry* chipBKE = &bookKeepingTable[transaction->Address.ChannelID][transaction->Address.ChipID];
		stream_id_type stream_id = transaction->Stream_id;

		for (unsigned int die_id = 0; die_id < die_no_per_chip; die_id++) {
			for (auto &tr : chipBKE->Die_book_keeping_records[die_id].ActiveTransactions) {
				if (tr->Stream_id == stream_id) {
					return tr;
				}
			}
		}

		return NULL;
	}

	bool NVM_PHY_ONFI_NVDDR2::Is_chip_busy(NVM_Transaction_Flash* transaction)
	{
		ChipBookKeepingEntry* chipBKE = &bookKeepingTable[transaction->Address.ChannelID][transaction->Address.ChipID];
		return (chipBKE->Status != ChipStatus::IDLE);
	}

	void NVM_PHY_ONFI_NVDDR2::Change_flash_page_status_for_preconditioning(const NVM::FlashMemory::Physical_Page_Address& page_address, const LPA_type lpa)
	{
		channels[page_address.ChannelID]->Chips[page_address.ChipID]->Change_memory_status_preconditioning(&page_address, &lpa);
	}

	void NVM_PHY_ONFI_NVDDR2::execute_cache_op()
	{

	}
	
	void NVM_PHY_ONFI_NVDDR2::Send_command_to_chip(std::list<NVM_Transaction_Flash*>& transaction_list, bool queue_cache_command, bool exec_cache_command)
	{
		ONFI_Channel_NVDDR2* target_channel = channels[transaction_list.front()->Address.ChannelID];

		NVM::FlashMemory::Flash_Chip* targetChip = target_channel->Chips[transaction_list.front()->Address.ChipID];
		ChipBookKeepingEntry* chipBKE = &bookKeepingTable[transaction_list.front()->Address.ChannelID][transaction_list.front()->Address.ChipID];
		DieBookKeepingEntry* dieBKE = &chipBKE->Die_book_keeping_records[transaction_list.front()->Address.DieID];

		assert(queue_cache_command == false || exec_cache_command == false);

		if (queue_cache_command) {
			// If this is a cache command, then the chip should be idle.
			assert(targetChip->cache_cmd_txns.size() == 0);
			for (auto &tr : transaction_list) {
				targetChip->cache_cmd_txns.push_back(tr);
			}
			sim_time_type tcommand = 0;
			if (transaction_list.front()->Type == Transaction_Type::READ) {
				bool use_CB = targetChip->CB_TXNS == 0;
				int readTXCount = 0;
				for (auto &tr : transaction_list) {
					tr->use_CB = use_CB;
					readTXCount++;
					for (auto &str : tr->same_operation_transactions) {
						str->use_CB = use_CB;
						readTXCount++;
					}
				}

				if (use_CB) {
					targetChip->CB_TXNS += readTXCount;
					// INFO(targetChip->ChannelID << " " << targetChip->ChipID << ": CREAD: " << transaction_list.size() << " on CB");
				} else {
					targetChip->PB_TXNS += readTXCount;
					// INFO(targetChip->ChannelID << " " << targetChip->ChipID << ": CREAD: " << transaction_list.size() << " on PB");
				}
				tcommand = target_channel->ReadCommandTime(transaction_list.size());
			} else if (transaction_list.front()->Type == Transaction_Type::WRITE) {
				assert(targetChip->CB_TXNS == 0);
				targetChip->CB_TXNS += transaction_list.size();
				tcommand += target_channel->ProgramCommandTime(transaction_list.size());
				for (auto t : transaction_list) tcommand += NVDDR2DataInTransferTime(t->real_transfer_bytes);
			} else {
				ERRO("Unexpected cache comamnd type!");
			}
			target_channel->SetStatus(BusChannelStatus::BUSY, targetChip);
			assert(targetChip->cache_command_in_cmd_in == false);
			targetChip->cache_command_in_cmd_in = true;
			Simulator->Register_sim_event(Simulator->Time() + tcommand, this, dieBKE, (int)NVDDR2_SimEventType::CACHE_COMMAND_TRANSFERRED);
			return;
		} else if (exec_cache_command) {
			if (transaction_list.front()->Type == Transaction_Type::READ) {
			} else if (transaction_list.front()->Type == Transaction_Type::WRITE) {
				assert(targetChip->CB_TXNS == 1 && targetChip->PB_TXNS == 0);
				targetChip->CB_TXNS = 0;
				targetChip->PB_TXNS = 1;
			} else {
				ERRO("Unexpected cache comamnd type!");
			}		
		} else {
			// command issued when chip is idle
			assert(targetChip->CB_TXNS == 0 && targetChip->PB_TXNS == 0);
			if (transaction_list.front()->Type == Transaction_Type::READ) {
				bool use_CB = false;
				int readTXCount = 0;
				for (auto &tr : transaction_list) {
					tr->use_CB = use_CB;
					readTXCount++;
					for (auto &str : tr->same_operation_transactions) {
						str->use_CB = use_CB;
						readTXCount++;
					}
				}
				targetChip->PB_TXNS += readTXCount;
				// INFO(targetChip->ChannelID << " " << targetChip->ChipID << ": NREAD: " << transaction_list.size() << " on PB");
			} else if (transaction_list.front()->Type == Transaction_Type::WRITE) {
				targetChip->PB_TXNS += transaction_list.size();
				auto t = static_cast<NVM_Transaction_Flash_WR*>(transaction_list.front());
				if (t->ExecutionMode == WriteExecutionModeType::SIMPLE) {
					assert(targetChip->CB_TXNS == 0 && targetChip->PB_TXNS == 1);
				} else {
					targetChip->CB_TXNS += transaction_list.size();
					assert(targetChip->CB_TXNS == 1 && targetChip->PB_TXNS == 1);
				}
			} else if (transaction_list.front()->Type == Transaction_Type::ERASE) {
			} else {
				ERRO("Unexpected cache comamnd type!");
			}
		}

		/*If this is not a die-interleaved command execution, and the channel is already busy,
		* then something illegarl is happening*/
		if (target_channel->GetStatus() == BusChannelStatus::BUSY && chipBKE->OngoingDieCMDTransfers.size() == 0 && !exec_cache_command) {
			PRINT_ERROR("Bus " << target_channel->ChannelID << ": starting communication on a busy flash channel!");
		}

		sim_time_type suspendTime = 0;
		if (exec_cache_command && dieBKE->ActiveTransactions.size()) {
			for (auto t : dieBKE->ActiveTransactions) {
				dieBKE->LastCMDTransfers.push_back(t);
				assert(t->Type == Transaction_Type::READ);
			}
			dieBKE->ActiveTransactions.clear();
			dieBKE->ClearCommand();
		}

		dieBKE->Free = false;
		dieBKE->ActiveCommand = new NVM::FlashMemory::Flash_Command();

		// Sort transactions in descending order.
		transaction_list.sort([targetChip](SSD_Components::NVM_Transaction_Flash *a, SSD_Components::NVM_Transaction_Flash *b) {
			return targetChip->Get_command_execution_latency(CMD_READ_PAGE_MULTIPLANE, a->Address.PageID) 
					>= targetChip->Get_command_execution_latency(CMD_READ_PAGE_MULTIPLANE, b->Address.PageID);
		});
		for (auto it = transaction_list.begin(); it != transaction_list.end(); it++) {
			(*it)->STAT_wait_time = Simulator->Time() - (*it)->Issue_time;
			dieBKE->ActiveTransactions.push_back(*it);
			dieBKE->ActiveCommand->Address.push_back((*it)->Address);
			NVM::FlashMemory::PageMetadata metadata;
			metadata.LPA = (*it)->LPA;
			dieBKE->ActiveCommand->Meta_data.push_back(metadata);

			for (auto &tr : (*it)->same_operation_transactions) {
				tr->STAT_wait_time = Simulator->Time() - tr->Issue_time;
				dieBKE->ActiveCommand->Address.push_back(tr->Address);
				dieBKE->ActiveCommand->Meta_data.push_back({ tr->LPA, 0});
				dieBKE->ActiveTransactions.push_back(tr);
			}
		}

		uint64_t command_latency = 0;

		switch (transaction_list.front()->Type) {
			case Transaction_Type::READ:
				if (transaction_list.size() == 1) {
					Stats::IssuedReadCMD++;
					dieBKE->ActiveCommand->CommandCode = CMD_READ_PAGE;
					DEBUG("Chip " << targetChip->ChannelID << ", " << targetChip->ChipID << ", " << transaction_list.front()->Address.DieID << ": Sending read command to chip for LPA: " << transaction_list.front()->LPA)
				} else {
					Stats::IssuedMultiplaneReadCMD++;
					dieBKE->ActiveCommand->CommandCode = CMD_READ_PAGE_MULTIPLANE;
					DEBUG("Chip " << targetChip->ChannelID << ", " << targetChip->ChipID << ", " << transaction_list.front()->Address.DieID << ": Sending multi-plane read command to chip for LPA: " << transaction_list.front()->LPA)
				}

				for (std::list<NVM_Transaction_Flash*>::iterator it = transaction_list.begin();
					it != transaction_list.end(); it++) {
					(*it)->STAT_transfer_time += target_channel->ReadCommandTime(transaction_list.size());
				}
				if (chipBKE->OngoingDieCMDTransfers.size() == 0) {
					targetChip->StartCMDXfer();
					chipBKE->Status = ChipStatus::CMD_IN;
					if (exec_cache_command) {
						chipBKE->Last_transfer_finish_time = Simulator->Time();
						Simulator->Register_sim_event(Simulator->Time(), this, dieBKE, (int)NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED_FROM_CACHE);
					} else {
						chipBKE->Last_transfer_finish_time = Simulator->Time() + suspendTime + target_channel->ReadCommandTime(transaction_list.size());
						Simulator->Register_sim_event(Simulator->Time() + suspendTime + target_channel->ReadCommandTime(transaction_list.size()), this,
							dieBKE, (int)NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED);
					}
				} else {
					assert(false);
				}
				chipBKE->OngoingDieCMDTransfers.push(dieBKE);

				command_latency = targetChip->Get_command_execution_latency(dieBKE->ActiveCommand->CommandCode, transaction_list.front()->Address.PageID);
				for (std::list<NVM_Transaction_Flash*>::iterator it = transaction_list.begin();
					it != transaction_list.end(); it++) {
						// std::cout << targetChip->Get_command_execution_latency(dieBKE->ActiveCommand->CommandCode, (*it)->Address.PageID) << " ";
						command_latency = std::max(command_latency, targetChip->Get_command_execution_latency(dieBKE->ActiveCommand->CommandCode, (*it)->Address.PageID));
				}

				dieBKE->Expected_finish_time = chipBKE->Last_transfer_finish_time + command_latency;
				if (chipBKE->Expected_command_exec_finish_time < dieBKE->Expected_finish_time) {
					chipBKE->Expected_command_exec_finish_time = dieBKE->Expected_finish_time;
				}
				break;
			case Transaction_Type::WRITE:
				if (((NVM_Transaction_Flash_WR*)transaction_list.front())->ExecutionMode == WriteExecutionModeType::SIMPLE) {
					if (transaction_list.size() == 1) {
						Stats::IssuedProgramCMD++;
						dieBKE->ActiveCommand->CommandCode = CMD_PROGRAM_PAGE;
						DEBUG("Chip " << targetChip->ChannelID << ", " << targetChip->ChipID << ", " << transaction_list.front()->Address.DieID << ": Sending program command to chip for LPA: " << transaction_list.front()->LPA)
					} else {
						Stats::IssuedMultiplaneProgramCMD++;
						dieBKE->ActiveCommand->CommandCode = CMD_PROGRAM_PAGE_MULTIPLANE;
						DEBUG("Chip " << targetChip->ChannelID << ", " << targetChip->ChipID << ", " << transaction_list.front()->Address.DieID << ": Sending multi-plane program command to chip for LPA: " << transaction_list.front()->LPA)
					}

					sim_time_type data_transfer_time = 0;

					for (std::list<NVM_Transaction_Flash*>::iterator it = transaction_list.begin();
						it != transaction_list.end(); it++) {
							auto t = NVDDR2DataInTransferTime((*it)->real_transfer_bytes);
							if (Device_Parameter_Set::gc_ignore_transfer && (*it)->Source != Transaction_Source_Type::USERIO && (*it)->Source != Transaction_Source_Type::CACHE) {
								t = 1;
							}
							(*it)->STAT_transfer_time += target_channel->ProgramCommandTime(plane_no_per_die) + t;
							data_transfer_time += t;

							if ((*it)->Source == Transaction_Source_Type::GC_WL) {
								Stats::total_gc_xfer_bytes += (*it)->real_transfer_bytes;
							}
					}
					if (chipBKE->OngoingDieCMDTransfers.size() == 0) {
						targetChip->StartCMDDataInXfer();
						chipBKE->Status = ChipStatus::CMD_DATA_IN;
						if (exec_cache_command) {
							chipBKE->Last_transfer_finish_time = Simulator->Time();
							Simulator->Register_sim_event(Simulator->Time(), this, dieBKE, (int)NVDDR2_SimEventType::PROGRAM_CMD_ADDR_DATA_TRANSFERRED_FROM_CACHE);
						} else {
							chipBKE->Last_transfer_finish_time = Simulator->Time() + suspendTime + target_channel->ProgramCommandTime(plane_no_per_die) + data_transfer_time;
							Simulator->Register_sim_event(Simulator->Time() + suspendTime + target_channel->ProgramCommandTime(plane_no_per_die) + data_transfer_time, this, dieBKE, (int)NVDDR2_SimEventType::PROGRAM_CMD_ADDR_DATA_TRANSFERRED);
						}
					} else {
						assert(false);
						dieBKE->DieInterleavedTime = suspendTime + target_channel->ProgramCommandTime(plane_no_per_die) + data_transfer_time;
						chipBKE->Last_transfer_finish_time += suspendTime + target_channel->ProgramCommandTime(plane_no_per_die) + data_transfer_time;
					}
					chipBKE->OngoingDieCMDTransfers.push(dieBKE);

					dieBKE->Expected_finish_time = chipBKE->Last_transfer_finish_time + targetChip->Get_command_execution_latency(dieBKE->ActiveCommand->CommandCode, dieBKE->ActiveCommand->Address[0].PageID);
					if (chipBKE->Expected_command_exec_finish_time < dieBKE->Expected_finish_time) {
						chipBKE->Expected_command_exec_finish_time = dieBKE->Expected_finish_time;
					}
				} else if (((NVM_Transaction_Flash_WR*)transaction_list.front())->ExecutionMode == WriteExecutionModeType::COPYBACK) {
					//Copyback write for GC
					assert(transaction_list.size() == 1);
					auto gc_tran = static_cast<NVM_Transaction_Flash_Copyback_WR*>(transaction_list.front());
					dieBKE->mrow_copyback_tx = gc_tran;
					auto mrow_reads = gc_tran->mrow_ops_a.size() ? gc_tran->mrow_ops_a : gc_tran->mrow_ops_b;

					if (mrow_reads.size() == 1) {
						Stats::IssuedCopybackReadCMD++;
						dieBKE->ActiveCommand->CommandCode = CMD_READ_PAGE_COPYBACK;
					} else {
						Stats::IssuedMultiplaneCopybackProgramCMD++;
						dieBKE->ActiveCommand->CommandCode = CMD_READ_PAGE_COPYBACK_MULTIPLANE;
					}
					dieBKE->ActiveCommand->Address.clear();
					dieBKE->ActiveTransactions.clear();
					dieBKE->ActiveCommand->Meta_data.clear();
					for (auto it = mrow_reads.begin(); it != mrow_reads.end(); it++) {
						(*it)->STAT_wait_time = Simulator->Time() - (*it)->Issue_time;
						dieBKE->ActiveTransactions.push_back(*it);
						dieBKE->ActiveCommand->Address.push_back((*it)->Address);
						NVM::FlashMemory::PageMetadata metadata;
						metadata.LPA = (*it)->LPA;
						dieBKE->ActiveCommand->Meta_data.push_back(metadata);
					}

					for (auto it = mrow_reads.begin(); it != mrow_reads.end(); it++) {
						(*it)->STAT_transfer_time += target_channel->ReadCommandTime(mrow_reads.size());
					}
					if (chipBKE->OngoingDieCMDTransfers.size() == 0) {
						targetChip->StartCMDXfer();
						chipBKE->Status = ChipStatus::CMD_IN;
						chipBKE->Last_transfer_finish_time = Simulator->Time() + suspendTime + target_channel->ReadCommandTime(mrow_reads.size());
						Simulator->Register_sim_event(Simulator->Time() + suspendTime + target_channel->ReadCommandTime(mrow_reads.size()), this,
							dieBKE, (int)NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED);
					} else {
						dieBKE->DieInterleavedTime = suspendTime + target_channel->ReadCommandTime(mrow_reads.size());
						chipBKE->Last_transfer_finish_time += suspendTime + target_channel->ReadCommandTime(mrow_reads.size());
					}
					chipBKE->OngoingDieCMDTransfers.push(dieBKE);

					dieBKE->Expected_finish_time = chipBKE->Last_transfer_finish_time + targetChip->Get_command_execution_latency(dieBKE->ActiveCommand->CommandCode, dieBKE->ActiveCommand->Address[0].PageID);
					if (chipBKE->Expected_command_exec_finish_time < dieBKE->Expected_finish_time) {
						chipBKE->Expected_command_exec_finish_time = dieBKE->Expected_finish_time;
					}
				} else {
					ERRO("NVM_PHY_ONFI_NVDDR2: Unhandled write transaction execution mode specified!");
				}
				break;
			case Transaction_Type::ERASE:
				//DEBUG2("Chip " << targetChip->ChannelID << ", " << targetChip->ChipID << ", " << transaction_list.front()->Address.DieID << ": Sending erase command to chip")
				if (transaction_list.size() == 1) {
					Stats::IssuedEraseCMD++;
					dieBKE->ActiveCommand->CommandCode = CMD_ERASE_BLOCK;
				} else {
					Stats::IssuedMultiplaneEraseCMD++;
					dieBKE->ActiveCommand->CommandCode = CMD_ERASE_BLOCK_MULTIPLANE;
				}

				for (std::list<NVM_Transaction_Flash*>::iterator it = transaction_list.begin();
					it != transaction_list.end(); it++) {
					(*it)->STAT_transfer_time += target_channel->EraseCommandTime(transaction_list.size());
				}
				if (chipBKE->OngoingDieCMDTransfers.size() == 0) {
					targetChip->StartCMDXfer();
					chipBKE->Status = ChipStatus::CMD_IN;
					chipBKE->Last_transfer_finish_time = Simulator->Time() + suspendTime + target_channel->EraseCommandTime(transaction_list.size());
					Simulator->Register_sim_event(Simulator->Time() + suspendTime + target_channel->EraseCommandTime(transaction_list.size()),
						this, dieBKE, (int)NVDDR2_SimEventType::ERASE_SETUP_COMPLETED);
				} else {
					dieBKE->DieInterleavedTime = suspendTime + target_channel->EraseCommandTime(transaction_list.size());
					chipBKE->Last_transfer_finish_time += suspendTime + target_channel->EraseCommandTime(transaction_list.size());
				}
				chipBKE->OngoingDieCMDTransfers.push(dieBKE);

				dieBKE->Expected_finish_time = chipBKE->Last_transfer_finish_time + targetChip->Get_command_execution_latency(dieBKE->ActiveCommand->CommandCode, dieBKE->ActiveCommand->Address[0].PageID);
				if (chipBKE->Expected_command_exec_finish_time < dieBKE->Expected_finish_time) {
					chipBKE->Expected_command_exec_finish_time = dieBKE->Expected_finish_time;
				}
				break;
			default:
				throw std::invalid_argument("NVM_PHY_ONFI_NVDDR2: Unhandled event specified!");
		}

		if (exec_cache_command == false) target_channel->SetStatus(BusChannelStatus::BUSY, targetChip);
	}

	void NVM_PHY_ONFI_NVDDR2::Send_AIMP_command_to_chip(std::list<NVM_Transaction_Flash*>& transaction_list)
	{
		assert(Device_Parameter_Set::Use_Copyback_for_GC == false);
		ONFI_Channel_NVDDR2* target_channel = channels[transaction_list.front()->Address.ChannelID];

		NVM::FlashMemory::Flash_Chip* targetChip = target_channel->Chips[transaction_list.front()->Address.ChipID];
		ChipBookKeepingEntry* chipBKE = &bookKeepingTable[transaction_list.front()->Address.ChannelID][transaction_list.front()->Address.ChipID];
		DieBookKeepingEntry* dieBKE = &chipBKE->Die_book_keeping_records[transaction_list.front()->Address.DieID];
		PlaneBookKeepingEntryInAIMP* AIMP_pbke = &dieBKE->pbkes_in_AIMP[transaction_list.front()->Address.PlaneID];

		if (!dieBKE->Is_AIMP_On()) {
			// ERRO("Die " << transaction_list.front()->Address.DieID << " is not in AIMP mode!");
			dieBKE->AIMP_Enable();
		}

		if (transaction_list.size() != 1) {
			ERRO("Die " << transaction_list.front()->Address.DieID << " is in AIMP mode and only accept single-transaction command!");
		}

		if (transaction_list.front()->Type != Transaction_Type::READ) {
			ERRO("Die " << transaction_list.front()->Address.DieID << " is in AIMP mode and only accept read command, while the current issued command is not READ!");
		}

		/*If this is not a die-interleaved command execution, and the channel is already busy,
		* then something illegarl is happening*/
		if (target_channel->GetStatus() == BusChannelStatus::BUSY && chipBKE->OngoingDieCMDTransfers.size() == 0) {
			PRINT_ERROR("Bus " << target_channel->ChannelID << ": starting communication on a busy flash channel!");
		}

		sim_time_type suspendTime = 0;
		if (!dieBKE->Free) {
			// TODO: Make AIMP support suspend.
			if (transaction_list.front()->SuspendRequired) {
				switch (dieBKE->ActiveTransactions.front()->Type) {
					case Transaction_Type::WRITE:
						Stats::IssuedSuspendProgramCMD++;
						suspendTime = target_channel->ProgramSuspendCommandTime() + targetChip->GetSuspendProgramTime();
						break;
					case Transaction_Type::ERASE:
						Stats::IssuedSuspendEraseCMD++;
						suspendTime = target_channel->EraseSuspendCommandTime() + targetChip->GetSuspendEraseTime();
						break;
					default:
						PRINT_ERROR("Read suspension is not supported!")
				}
				targetChip->Suspend(transaction_list.front()->Address.DieID);
				dieBKE->PrepareSuspend();
				if (chipBKE->OngoingDieCMDTransfers.size()) {
					chipBKE->PrepareSuspend();
				}
			} else {
				// IN AIMP mode, chip can still execute read commands when die/chip is in busy reading.
				// PRINT_ERROR("Read suspension is not supported!")
			}
		}

		assert(transaction_list.size() == 1);

		AIMP_pbke->Free = false;
		AIMP_pbke->ActiveTransaction = transaction_list.front();
		AIMP_pbke->ActiveCommand = new NVM::FlashMemory::Flash_Command();
		AIMP_pbke->ActiveCommand->IsAIMP_Read = true;

		for (std::list<NVM_Transaction_Flash*>::iterator it = transaction_list.begin(); it != transaction_list.end(); it++) {
			(*it)->STAT_wait_time = Simulator->Time() - (*it)->Issue_time;
			AIMP_pbke->ActiveTransaction = *it;
			AIMP_pbke->ActiveCommand->Address.push_back((*it)->Address);
			AIMP_pbke->ActiveCommand->Meta_data.push_back({ (*it)->LPA });
			AIMP_pbke->TransferTransactions++;
			dieBKE->ActiveTransactions.push_back(*it);

			for (auto &tr : (*it)->same_operation_transactions) {
				tr->STAT_wait_time = Simulator->Time() - tr->Issue_time;
				AIMP_pbke->ActiveCommand->Address.push_back(tr->Address);
				AIMP_pbke->ActiveCommand->Meta_data.push_back({ tr->LPA });
				AIMP_pbke->TransferTransactions++;
				dieBKE->ActiveTransactions.push_back(tr);
			}
		}

		uint64_t command_latency = 0;

		switch (transaction_list.front()->Type) {
			case Transaction_Type::READ:
				if (transaction_list.size() == 1) {
					Stats::IssuedReadCMD++;
					AIMP_pbke->ActiveCommand->CommandCode = CMD_READ_PAGE;
					DEBUG("Chip " << targetChip->ChannelID << ", " << targetChip->ChipID << ", " << transaction_list.front()->Address.DieID << ": Sending read command to chip for LPA: " << transaction_list.front()->LPA)
				} else {
					ERRO("AIMP mode does not support multiplane read command!");
				}

				transaction_list.front()->STAT_transfer_time += target_channel->ReadCommandTime(transaction_list.size());
				if (chipBKE->OngoingDieCMDTransfers.size() == 0) {
					targetChip->StartCMDXfer();
					chipBKE->Status = ChipStatus::CMD_IN;
					chipBKE->Last_transfer_finish_time = Simulator->Time() + suspendTime + target_channel->ReadCommandTime(transaction_list.size());
					Simulator->Register_sim_event(Simulator->Time() + suspendTime + target_channel->ReadCommandTime(transaction_list.size()), this, AIMP_pbke, (int)NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED_AIMP);
				} else {
					dieBKE->DieInterleavedTime = suspendTime + target_channel->ReadCommandTime(transaction_list.size());
					chipBKE->Last_transfer_finish_time += suspendTime + target_channel->ReadCommandTime(transaction_list.size());
				}
				/* FIXME: We force PlaneBookKeepingEntry* into DieBookKeepingEntry* to do the trick. It can be processed in an elegant way. */
				/* One chip must be connected to only one die. So if die is in AIMP mode, chip is in AIMP mode. */
				if (dieBKE->Is_AIMP_On()) {
					chipBKE->OngoingDieCMDTransfers.push((DieBookKeepingEntry*)AIMP_pbke);
				} else {
					ERRO("Die is not in AIMP mode when sending AIMP command!");
				}

				command_latency = targetChip->Get_command_execution_latency(AIMP_pbke->ActiveCommand->CommandCode, transaction_list.front()->Address.PageID);

				// dieBKE->Expected_finish_time = chipBKE->Last_transfer_finish_time + command_latency;
				AIMP_pbke->Expected_finish_time = chipBKE->Last_transfer_finish_time + command_latency;
				if (chipBKE->Expected_command_exec_finish_time < AIMP_pbke->Expected_finish_time) {
					chipBKE->Expected_command_exec_finish_time = AIMP_pbke->Expected_finish_time;
				}

				if (dieBKE->Expected_finish_time < AIMP_pbke->Expected_finish_time) {
					dieBKE->Expected_finish_time = AIMP_pbke->Expected_finish_time;
				}

				break;
			case Transaction_Type::WRITE:
				ERRO("Write command is not supported in AIMP mode!");
				break;
			case Transaction_Type::ERASE:
				ERRO("Write command is not supported in AIMP mode!");
				break;
			default:
				throw std::invalid_argument("NVM_PHY_ONFI_NVDDR2: Unhandled event specified!");
		}

		target_channel->SetStatus(BusChannelStatus::BUSY, targetChip);
	}

	void DieBookKeepingEntry::AIMP_Enable()
	{
		AIMP_enabled = true;

		int plane_no_per_die = Device_Parameter_Set::Flash_Parameters.Plane_No_Per_Die;
		for (int i = 0; i < plane_no_per_die; i++) {
			pbkes_in_AIMP[i].ActiveCommand = nullptr;
			pbkes_in_AIMP[i].ActiveTransaction = nullptr;
			pbkes_in_AIMP[i].Free = true;
			pbkes_in_AIMP[i].Expected_finish_time = INVALID_TIME;
		}
	}

	void DieBookKeepingEntry::AIMP_Disable()
	{
		AIMP_enabled = false;

		int plane_no_per_die = Device_Parameter_Set::Flash_Parameters.Plane_No_Per_Die;
		for (int i = 0; i < plane_no_per_die; i++) {
			pbkes_in_AIMP[i].ActiveCommand = nullptr;
			pbkes_in_AIMP[i].ActiveTransaction = nullptr;
			pbkes_in_AIMP[i].Free = true;
			pbkes_in_AIMP[i].Expected_finish_time = INVALID_TIME;
		}
	}

	void NVM_PHY_ONFI_NVDDR2::Change_memory_status_preconditioning(const NVM::NVM_Memory_Address* address, const void* status_info)
	{
		channels[((NVM::FlashMemory::Physical_Page_Address*)address)->ChannelID]->Chips[((NVM::FlashMemory::Physical_Page_Address*)address)->ChipID]->Change_memory_status_preconditioning(address, status_info);
	}

	void copy_read_data_to_transaction(NVM_Transaction_Flash_RD* read_transaction, NVM::FlashMemory::Flash_Command* command)
	{
		int i = 0;
		for (auto &address : command->Address) {
			if (address.PlaneID == read_transaction->Address.PlaneID && address.SubpageID == read_transaction->Address.SubpageID && command->Meta_data[i].LPA != NO_LPA) {
				read_transaction->LPA = command->Meta_data[i].LPA;
			}
			i++;
		}
	}

	void NVM_PHY_ONFI_NVDDR2::Execute_simulator_event(MQSimEngine::Sim_Event* ev)
	{
		DieBookKeepingEntry* dieBKE = (DieBookKeepingEntry*)ev->Parameters;
		PlaneBookKeepingEntryInAIMP* AIMP_pbke = (PlaneBookKeepingEntryInAIMP*)ev->Parameters;

		flash_channel_ID_type channel_id;
		ONFI_Channel_NVDDR2* targetChannel;
		NVM::FlashMemory::Flash_Chip* targetChip;
		ChipBookKeepingEntry *chipBKE;

		// If its an AIMP event, re-initilize the parameters.
		if ((NVDDR2_SimEventType)ev->Type == NVDDR2_SimEventType::READ_DATA_TRANSFERRED_AIMP || (NVDDR2_SimEventType)ev->Type == NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED_AIMP) {
			channel_id = AIMP_pbke->ChannelID;
			targetChannel = channels[channel_id];
			targetChip = targetChannel->Chips[AIMP_pbke->ChipID];
			chipBKE = &bookKeepingTable[channel_id][targetChip->ChipID];

			dieBKE = &chipBKE->Die_book_keeping_records[AIMP_pbke->DieID];
		} else {
			NVM::FlashMemory::Physical_Page_Address addr;
			if (dieBKE->ActiveTransactions.size() == 0) {
				if (dieBKE->ActiveTransfer) {
					addr = dieBKE->ActiveTransfer->Address; // special case for copyback transfer. at this time, dieBKE active transactions may be empty.
				} else {
					addr.ChannelID = dieBKE->ChannelID;
					addr.ChipID = dieBKE->ChipID;
					addr.DieID = dieBKE->DieID;
					// planeID, pageID, subpageID are not important here.
					assert((NVDDR2_SimEventType)ev->Type == NVDDR2_SimEventType::CACHE_COMMAND_TRANSFERRED || (NVDDR2_SimEventType)ev->Type == NVDDR2_SimEventType::EXECUTE_COMMAND_FROM_CACHE);
				}
			} else {
				addr = dieBKE->ActiveTransactions.front()->Address;
			}
			channel_id = addr.ChannelID;
			targetChannel = channels[channel_id];
			targetChip = targetChannel->Chips[addr.ChipID];
			chipBKE = &bookKeepingTable[channel_id][targetChip->ChipID];
		}

		bool exec_cache_command = false;
		if (ev->Type == static_cast<int>(NVDDR2_SimEventType::EXECUTE_COMMAND_FROM_CACHE)) {
			exec_cache_command = true;
		}
		if (ev->Type == static_cast<int>(NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED_FROM_CACHE)) {
			exec_cache_command = true;
		}
		if (ev->Type == static_cast<int>(NVDDR2_SimEventType::PROGRAM_CMD_ADDR_DATA_TRANSFERRED_FROM_CACHE)) {
			exec_cache_command = true;
		}


		switch ((NVDDR2_SimEventType)ev->Type) {
			case NVDDR2_SimEventType::EXECUTE_COMMAND_FROM_CACHE:
			case NVDDR2_SimEventType::CACHE_COMMAND_TRANSFERRED:
				if (exec_cache_command == false) targetChannel->SetStatus(BusChannelStatus::IDLE, targetChip);
				if (ev->Type == (int)(NVDDR2_SimEventType::CACHE_COMMAND_TRANSFERRED)) {
					assert(targetChip->cache_command_in_cmd_in == true);
					targetChip->cache_command_in_cmd_in = false;
				}
				if (chipBKE->No_of_active_dies == 0) {
					// directly execute when channel is idle and chip is possible.
					auto tr = static_cast<NVM_Transaction_Flash*>(targetChip->cache_cmd_txns.front());
					if (tr->Type == Transaction_Type::READ) {
						std::list<NVM_Transaction_Flash*> trs;
						for (auto t : targetChip->cache_cmd_txns) {
							trs.push_back(static_cast<NVM_Transaction_Flash*>(t));
						}
						targetChip->cache_cmd_txns.clear();
						Send_command_to_chip(trs, false, true);
					} else if (tr->Type == Transaction_Type::WRITE) {
						std::list<NVM_Transaction_Flash*> trs;
						for (auto t : targetChip->cache_cmd_txns) {
							trs.push_back(static_cast<NVM_Transaction_Flash*>(t));
						}
						targetChip->cache_cmd_txns.clear();
						Send_command_to_chip(trs, false, true);
					} else {
						ERRO("Illegal transaction type in CACHE_COMMAND_TRANSFERRED event!");
					}
				} 
				// chip is not possible, free channel.
				// since for cache command we never change channel status, we must free it here.
				break;
			case NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED:
			case NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED_FROM_CACHE:
				//DEBUG2("Chip " << targetChip->ChannelID << ", " << targetChip->ChipID << ", " << dieBKE->ActiveTransactions.front()->Address.DieID << ": READ_CMD_ADDR_TRANSFERRED ")
				if (dieBKE->ActiveTransactions.front()->Type == Transaction_Type::READ) {
					targetChip->EndCMDXfer(dieBKE->ActiveCommand);
					for (auto tr : dieBKE->ActiveTransactions) {
						tr->STAT_execution_time = targetChip->Get_command_execution_latency(dieBKE->ActiveCommand->CommandCode, tr->Address.PageID);
					}
					chipBKE->OngoingDieCMDTransfers.pop();
					chipBKE->No_of_active_dies++;
					if (chipBKE->OngoingDieCMDTransfers.size() > 0) {
						assert(false);
						perform_interleaved_cmd_data_transfer(targetChip, chipBKE->OngoingDieCMDTransfers.front());
						return;
					} else {
						chipBKE->Status = ChipStatus::READING;
						if (ev->Type != static_cast<int>(NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED_FROM_CACHE)) {
							targetChannel->SetStatus(BusChannelStatus::IDLE, targetChip);
						}
					}
				} else if (dieBKE->ActiveTransactions.front()->Type == Transaction_Type::WRITE && static_cast<NVM_Transaction_Flash_WR*>(dieBKE->ActiveTransactions.front())->ExecutionMode == WriteExecutionModeType::COPYBACK) {
					// this is copyback read.
					targetChip->EndCMDXfer(dieBKE->ActiveCommand);
					auto gc_tran = dieBKE->mrow_copyback_tx;
					for (auto t : dieBKE->ActiveTransactions) t->STAT_execution_time = targetChip->Get_command_execution_latency(dieBKE->ActiveCommand->CommandCode, t->Address.PageID);
					chipBKE->OngoingDieCMDTransfers.pop();
					chipBKE->No_of_active_dies++;
					if (chipBKE->OngoingDieCMDTransfers.size() > 0) {
						perform_interleaved_cmd_data_transfer(targetChip, chipBKE->OngoingDieCMDTransfers.front());
						return;
					} else {
						chipBKE->Status = ChipStatus::READING;
						targetChannel->SetStatus(BusChannelStatus::IDLE, targetChip);
					}
				} else {
					ERRO("Illegal transaction type in READ_CMD_ADDR_TRANSFERRED event!");
				}
				break;
			case NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED_AIMP:
				//DEBUG2("Chip " << targetChip->ChannelID << ", " << targetChip->ChipID << ", " << dieBKE->ActiveTransactions.front()->Address.DieID << ": READ_CMD_ADDR_TRANSFERRED ")
				targetChip->EndCMDXfer(AIMP_pbke->ActiveCommand);
				AIMP_pbke->ActiveTransaction->STAT_execution_time = targetChip->Get_command_execution_latency(AIMP_pbke->ActiveCommand->CommandCode, AIMP_pbke->ActiveTransaction->Address.PageID);

				chipBKE->OngoingDieCMDTransfers.pop();

				// FIXME: Current implementation relies on that each chip is connected to only one die.
				// No_of_active_dies == 0 means the current transaction is the first AIMP transaction on this die/chip.
				if (chipBKE->No_of_active_dies == 0) {
					chipBKE->No_of_active_dies++;
				}

				if (chipBKE->OngoingDieCMDTransfers.size() > 0) {
					perform_interleaved_AIMP_cmd_data_transfer(targetChip, (PlaneBookKeepingEntryInAIMP*)chipBKE->OngoingDieCMDTransfers.front(), dieBKE->DieInterleavedTime);
					return;
				} else {
					chipBKE->Status = ChipStatus::READING;
					targetChannel->SetStatus(BusChannelStatus::IDLE, targetChip);
				}
				break;
			case NVDDR2_SimEventType::ERASE_SETUP_COMPLETED:
				//DEBUG2("Chip " << targetChip->ChannelID << ", " << targetChip->ChipID << ", " << dieBKE->ActiveTransactions.front()->Address.DieID << ": ERASE_SETUP_COMPLETED ")
				targetChip->EndCMDXfer(dieBKE->ActiveCommand);
				for (auto &tr : dieBKE->ActiveTransactions) {
					tr->STAT_execution_time = dieBKE->Expected_finish_time - Simulator->Time();
				}
				chipBKE->OngoingDieCMDTransfers.pop();
				chipBKE->No_of_active_dies++;
				if (chipBKE->OngoingDieCMDTransfers.size() > 0) {
					perform_interleaved_cmd_data_transfer(targetChip, chipBKE->OngoingDieCMDTransfers.front());
					return;
				} else {
					chipBKE->Status = ChipStatus::ERASING;
					targetChannel->SetStatus(BusChannelStatus::IDLE, targetChip);
				}
				break;
			case NVDDR2_SimEventType::PROGRAM_CMD_ADDR_DATA_TRANSFERRED:
			case NVDDR2_SimEventType::PROGRAM_CMD_ADDR_DATA_TRANSFERRED_FROM_CACHE:
			case NVDDR2_SimEventType::PROGRAM_COPYBACK_CMD_ADDR_TRANSFERRED:
				targetChip->EndCMDDataInXfer(dieBKE->ActiveCommand);
				for (auto &tr : dieBKE->ActiveTransactions) {
					tr->STAT_execution_time = dieBKE->Expected_finish_time - Simulator->Time();
				}
				chipBKE->OngoingDieCMDTransfers.pop();
				chipBKE->No_of_active_dies++;
				assert(chipBKE->OngoingDieCMDTransfers.size() == 0);
				if (chipBKE->OngoingDieCMDTransfers.size() > 0)
				{
					perform_interleaved_cmd_data_transfer(targetChip, chipBKE->OngoingDieCMDTransfers.front());
					return;
				} else {
					chipBKE->Status = ChipStatus::WRITING;
					if (ev->Type != static_cast<int>(NVDDR2_SimEventType::PROGRAM_CMD_ADDR_DATA_TRANSFERRED_FROM_CACHE)) {
						targetChannel->SetStatus(BusChannelStatus::IDLE, targetChip);
					}
					if (Device_Parameter_Set::Use_Copyback_for_GC) {
						if (ev->Type == static_cast<int>(NVDDR2_SimEventType::PROGRAM_COPYBACK_CMD_ADDR_TRANSFERRED)) {
							// copyback write transfer data for parity computation.
							auto subpage_bytes = (Device_Parameter_Set::Flash_Parameters.Page_Capacity + Device_Parameter_Set::Flash_Parameters.Page_Metadat_Capacity) / Device_Parameter_Set::SubpagesPerPage;
							auto t = dieBKE->ActiveTransactions.front();
							for (int i = 0; i < plane_no_per_die * Device_Parameter_Set::SubpagesPerPage; i++) {
								// Just for transfer. Dont care the content.
								auto copyback_transfer = new NVM_Transaction_Flash_RD(Transaction_Source_Type::COPYBACK_TRANSFER, t->Stream_id, subpage_bytes, t->LPA, t->PPA, 0, 0, 0, 0, 0);
								copyback_transfer->Address = t->Address;
								copyback_transfer->PPA = t->PPA;
								copyback_transfer->real_transfer_bytes = subpage_bytes;
								WaitingGCRead_TX[targetChip->ChannelID].push_back(copyback_transfer);
								chipBKE->WaitingReadTXCount++;
							}
						}
					}
				}
				break;
			case NVDDR2_SimEventType::READ_DATA_TRANSFERRED_AIMP:
				// subpage AIMP ODWP copyback
				targetChip->EndDataOutXfer(AIMP_pbke->ActiveCommand);
				// The transaction waiting to be transferred must be the transaction on the plane.
				copy_read_data_to_transaction((NVM_Transaction_Flash_RD*)AIMP_pbke->ActiveTransaction, AIMP_pbke->ActiveCommand);

				broadcastTransactionServicedSignal(AIMP_pbke->ActiveTransaction);

				for (std::list<NVM_Transaction_Flash*>::iterator it = dieBKE->ActiveTransactions.begin();
					it != dieBKE->ActiveTransactions.end(); it++) {
					if ((*it) == AIMP_pbke->ActiveTransaction) {
						dieBKE->ActiveTransactions.erase(it);
						break;
					}
				}
				AIMP_pbke->ActiveTransaction = nullptr;

				AIMP_pbke->TransferTransactions--;
				if (AIMP_pbke->TransferTransactions == 0) {
					AIMP_pbke->ClearCommand();
				}

				if (dieBKE->ActiveTransactions.size() == 0) {
					dieBKE->ClearCommand();
					dieBKE->AIMP_Disable();
				}

				chipBKE->WaitingReadTXCount--;
				if (chipBKE->No_of_active_dies == 0) {
					// Notice: chip status is set here.
					if (chipBKE->WaitingReadTXCount == 0) {
						chipBKE->Status = ChipStatus::IDLE;
					} else {
						chipBKE->Status = ChipStatus::WAIT_FOR_DATA_OUT;
					}
				}
				if (chipBKE->Status == ChipStatus::IDLE) {
					if (dieBKE->Suspended) {
						send_resume_command_to_chip(targetChip, chipBKE);
					}
				}
				targetChannel->SetStatus(BusChannelStatus::IDLE, targetChip);
				break;
			case NVDDR2_SimEventType::READ_DATA_TRANSFERRED:
			{
				bool is_copyback_transfer_for_parity = dieBKE->ActiveTransfer->Source == Transaction_Source_Type::COPYBACK_TRANSFER;
				if (is_copyback_transfer_for_parity) {
					targetChip->DieEndDataOutXfer(0);
					delete dieBKE->ActiveTransfer;
					dieBKE->ActiveTransfer = NULL;
					chipBKE->WaitingReadTXCount--;
					if (chipBKE->No_of_active_dies == 0) {
						if (chipBKE->WaitingReadTXCount == 0) {
							chipBKE->Status = ChipStatus::IDLE;
						} else {
							chipBKE->Status = ChipStatus::WAIT_FOR_DATA_OUT;
						}
					}

					targetChannel->SetStatus(BusChannelStatus::IDLE, targetChip);
					break;
				}
				bool is_mrow_readout = dieBKE->ActiveTransfer->Type == Transaction_Type::WRITE && static_cast<NVM_Transaction_Flash_WR*>(dieBKE->ActiveTransfer)->ExecutionMode == WriteExecutionModeType::COPYBACK;
				if (is_mrow_readout) {
					// copyback read
					targetChip->EndDataOutXfer(dieBKE->ActiveCommand);
					broadcastTransactionServicedSignal(dieBKE->ActiveTransfer);
					dieBKE->ActiveTransfer = NULL;
					chipBKE->WaitingReadTXCount--;
					// mrow copyback write is already finished
					if (chipBKE->No_of_active_dies == 0) {
						if (chipBKE->WaitingReadTXCount == 0) {
							chipBKE->Status = ChipStatus::IDLE;
						} else {
							chipBKE->Status = ChipStatus::WAIT_FOR_DATA_OUT;
						}
					}

					targetChannel->SetStatus(BusChannelStatus::IDLE, targetChip);
					break;
				}
				//DEBUG2("Chip " << targetChip->ChannelID << ", " << targetChip->ChipID << ", " << dieBKE->ActiveTransactions.front()->Address.DieID << ": READ_DATA_TRANSFERRED ")
				targetChip->DieEndDataOutXfer(0);
				if (dieBKE->ActiveTransfer->use_CB) {
					targetChip->CB_TXNS--;
					assert(targetChip->CB_TXNS >= 0);
					// INFO(targetChip->ChannelID << " " << targetChip->ChipID << ": Readout, left " << targetChip->CB_TXNS << " on CB");
				} else {
					targetChip->PB_TXNS--;
					assert(targetChip->PB_TXNS >= 0);
					// INFO(targetChip->ChannelID << " " << targetChip->ChipID << ": Readout, left " << targetChip->PB_TXNS << " on PB");
				}

				{
					bool found = false;
					auto it = std::find(dieBKE->ActiveTransactions.begin(), dieBKE->ActiveTransactions.end(), dieBKE->ActiveTransfer);
					if (it != dieBKE->ActiveTransactions.end()) {
						found = true;
						dieBKE->ActiveTransactions.erase(it);
					}
					it = std::find(dieBKE->LastCMDTransfers.begin(), dieBKE->LastCMDTransfers.end(), dieBKE->ActiveTransfer);
					if (it != dieBKE->LastCMDTransfers.end()) {
						found = true;
						dieBKE->LastCMDTransfers.erase(it);
					}
					assert(found == true);
				}
				broadcastTransactionServicedSignal(dieBKE->ActiveTransfer);

				dieBKE->ActiveTransfer = NULL;
				if (dieBKE->ActiveTransactions.size() == 0) {
					dieBKE->ClearCommand();
				}

				chipBKE->WaitingReadTXCount--;
				if (chipBKE->No_of_active_dies == 0) {
					if (chipBKE->WaitingReadTXCount == 0) {
						chipBKE->Status = ChipStatus::IDLE;
					} else {
						chipBKE->Status = ChipStatus::WAIT_FOR_DATA_OUT;
					}
				}
				if (chipBKE->Status == ChipStatus::IDLE) {
					if (dieBKE->Suspended) {
						send_resume_command_to_chip(targetChip, chipBKE);
					}
				}
				targetChannel->SetStatus(BusChannelStatus::IDLE, targetChip);
				break;
			}
			default:
				PRINT_ERROR("Unknown simulation event specified for NVM_PHY_ONFI_NVDDR2!")
		}

		// chip automatically execute commands from cache, nothing to do with channels.
		if (exec_cache_command == true) {
			return;
		}

		/* Copyback requests are prioritized over other type of requests since they need very short transfer time.
		In addition, they are just used for GC purpose. */
		if (WaitingCopybackReads[channel_id].size() > 0) {
			DieBookKeepingEntry* waitingBKE = WaitingCopybackReads[channel_id].front();
			targetChip = channels[channel_id]->Chips[waitingBKE->ActiveTransactions.front()->Address.ChipID];
			ChipBookKeepingEntry* waitingChipBKE = &bookKeepingTable[channel_id][targetChip->ChipID];
			if (waitingBKE->ActiveTransactions.size() > 1) {
				Stats::IssuedMultiplaneCopybackReadCMD++;
				waitingBKE->ActiveCommand->CommandCode = CMD_READ_PAGE_COPYBACK_MULTIPLANE;
			} else {
				Stats::IssuedCopybackReadCMD++;
				waitingBKE->ActiveCommand->CommandCode = CMD_READ_PAGE_COPYBACK;
			}
			targetChip->StartCMDXfer();
			waitingChipBKE->Status = ChipStatus::CMD_IN;
			Simulator->Register_sim_event(Simulator->Time() + this->channels[channel_id]->ReadCommandTime(waitingBKE->ActiveTransactions.size()), this, waitingBKE, (int)NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED);
			waitingChipBKE->OngoingDieCMDTransfers.push(waitingBKE);

			waitingBKE->Expected_finish_time = Simulator->Time() + this->channels[channel_id]->ProgramCommandTime(plane_no_per_die) + targetChip->Get_command_execution_latency(waitingBKE->ActiveCommand->CommandCode, waitingBKE->ActiveCommand->Address[0].PageID);
			if (waitingChipBKE->Expected_command_exec_finish_time < waitingBKE->Expected_finish_time) {
				waitingChipBKE->Expected_command_exec_finish_time = waitingBKE->Expected_finish_time;
			}

			WaitingCopybackReads[channel_id].pop_front();
			channels[channel_id]->SetStatus(BusChannelStatus::BUSY, targetChip);

			return;
		}
		if (WaitingCopybackWrites[channel_id].size() > 0) {
			DieBookKeepingEntry* waitingBKE = WaitingCopybackWrites[channel_id].front();
			// mrow copyback write must ensure no mrow copyback readout is ongoing.
			bool ongoing_mrow_readout = false;
			// TODO: if one chip can do copyback write then we do it.
			if (WaitingGCRead_TX[channel_id].size() > 0) {
				auto chip_id = waitingBKE->ActiveTransactions.front()->Address.ChipID;
				for (auto &tx : WaitingGCRead_TX[channel_id]) {
					// Copyback transfer for parity can happen in writes.
					if(tx.transaction_->Source == Transaction_Source_Type::COPYBACK_TRANSFER) continue;
					if(tx.transaction_->Address.ChipID == chip_id) {
						ongoing_mrow_readout = true;
						break;
					}
				}
			}

			if (!ongoing_mrow_readout) {
				targetChip = channels[channel_id]->Chips[waitingBKE->ActiveTransactions.front()->Address.ChipID];
				ChipBookKeepingEntry* waitingChipBKE = &bookKeepingTable[channel_id][targetChip->ChipID];
				if (waitingBKE->ActiveTransactions.size() > 1) {
					Stats::IssuedMultiplaneCopybackProgramCMD++;
					waitingBKE->ActiveCommand->CommandCode = CMD_PROGRAM_PAGE_COPYBACK_MULTIPLANE;
				} else {
					Stats::IssuedCopybackProgramCMD++;
					waitingBKE->ActiveCommand->CommandCode = CMD_PROGRAM_PAGE_COPYBACK;
				}
				targetChip->StartCMDXfer();
				waitingChipBKE->Status = ChipStatus::CMD_IN;

				assert(waitingChipBKE->OngoingDieCMDTransfers.size() == 0);
				auto Ttransfer = this->channels[channel_id]->ProgramCommandTime(plane_no_per_die);
				Simulator->Register_sim_event(Simulator->Time() + Ttransfer, this, waitingBKE, (int)NVDDR2_SimEventType::PROGRAM_COPYBACK_CMD_ADDR_TRANSFERRED);
				waitingChipBKE->OngoingDieCMDTransfers.push(waitingBKE);

				waitingBKE->Expected_finish_time = Simulator->Time() + this->channels[channel_id]->ProgramCommandTime(plane_no_per_die) + targetChip->Get_command_execution_latency(waitingBKE->ActiveCommand->CommandCode, waitingBKE->ActiveCommand->Address[0].PageID);
				if (waitingChipBKE->Expected_command_exec_finish_time < waitingBKE->Expected_finish_time) {
					waitingChipBKE->Expected_command_exec_finish_time = waitingBKE->Expected_finish_time;
				}

				WaitingCopybackWrites[channel_id].pop_front();
				channels[channel_id]->SetStatus(BusChannelStatus::BUSY, targetChip);

				return;
			}
		}

		if (targetChannel->GetStatus() == BusChannelStatus::IDLE) {
			broadcastChannelIdleSignal(channel_id);
		}

		if (targetChannel->GetStatus() == BusChannelStatus::BUSY) return;

		if (WaitingMappingRead_TX[channel_id].size() > 0) {
			NVM_Transaction_Flash_RD* waitingTR = (NVM_Transaction_Flash_RD*)WaitingMappingRead_TX[channel_id].front().transaction_;
			WaitingMappingRead_TX[channel_id].pop_front();
			transfer_read_data_from_chip(&bookKeepingTable[channel_id][waitingTR->Address.ChipID],
				&(bookKeepingTable[channel_id][waitingTR->Address.ChipID].Die_book_keeping_records[waitingTR->Address.DieID]), waitingTR);

			return;
		}
		if (WaitingReadTX[channel_id].size() > 0) {
			NVM_Transaction_Flash_RD* waitingTR = (NVM_Transaction_Flash_RD*)WaitingReadTX[channel_id].front().transaction_;
			WaitingReadTX[channel_id].pop_front();
			transfer_read_data_from_chip(&bookKeepingTable[channel_id][waitingTR->Address.ChipID],
				&(bookKeepingTable[channel_id][waitingTR->Address.ChipID].Die_book_keeping_records[waitingTR->Address.DieID]), waitingTR);

			return;
		}
		if (WaitingGCRead_TX[channel_id].size() > 0) {
			NVM_Transaction_Flash_RD* waitingTR = (NVM_Transaction_Flash_RD*)WaitingGCRead_TX[channel_id].front().transaction_;
			WaitingGCRead_TX[channel_id].pop_front();
			transfer_read_data_from_chip(&bookKeepingTable[channel_id][waitingTR->Address.ChipID],
				&(bookKeepingTable[channel_id][waitingTR->Address.ChipID].Die_book_keeping_records[waitingTR->Address.DieID]), waitingTR);
			return;
		}
	}

	inline void NVM_PHY_ONFI_NVDDR2::handle_ready_signal_from_chip_AIMP(NVM::FlashMemory::Flash_Chip* chip, NVM::FlashMemory::Flash_Command* command)
	{
		ChipBookKeepingEntry *chipBKE = &_my_instance->bookKeepingTable[chip->ChannelID][chip->ChipID];
		DieBookKeepingEntry *dieBKE = &(chipBKE->Die_book_keeping_records[command->Address[0].DieID]);
		PlaneBookKeepingEntryInAIMP *AIMP_pbke = &dieBKE->pbkes_in_AIMP[command->Address[0].PlaneID];

		if (command->isSubCommand) {
			ERRO("Quick Transfer is ILLEGAL is not supported in AIMP mode!");
		}

		switch (command->CommandCode)
		{
		case CMD_READ_PAGE:
		case CMD_READ_PAGE_MULTIPLANE:
			DEBUG("Chip " << chip->ChannelID << ", " << chip->ChipID << ": finished  read command")
			if (chip->AIMP_ReadCommands_OnDie_End(command->Address[0].DieID)) {
				chipBKE->No_of_active_dies--;
				if (chipBKE->No_of_active_dies) {
					ERRO("No_of_active_dies != 0 when die becomes inactive.");
				}

				if (chipBKE->No_of_active_dies == 0)//After finishing the last command, the chip state is changed
					chipBKE->Status = ChipStatus::WAIT_FOR_DATA_OUT;
			}

			{
				std::list<NVM_Transaction_Flash *> to_move(AIMP_pbke->ActiveTransaction->same_operation_transactions);
				to_move.push_front(AIMP_pbke->ActiveTransaction);
				for (auto &tr : to_move) {
					chipBKE->WaitingReadTXCount++;
					switch (tr->Source)
					{
					case Transaction_Source_Type::CACHE:
					case Transaction_Source_Type::USERIO:
					case Transaction_Source_Type::REPAIR:
						_my_instance->WaitingReadTX[chip->ChannelID].push_back(tr);
						break;
					case Transaction_Source_Type::GC_WL:
						_my_instance->WaitingGCRead_TX[chip->ChannelID].push_back(tr);
						break;
					case Transaction_Source_Type::MAPPING:
						_my_instance->WaitingMappingRead_TX[chip->ChannelID].push_back(tr);
						break;
					default:
						ERRO("Unknown transaction source type specified for NVM_PHY_ONFI_NVDDR2!")
					}
				}
			}

			if (_my_instance->channels[chip->ChannelID]->GetStatus() == BusChannelStatus::IDLE) {
				Flash_Transaction_Queue *q = nullptr;
				if (_my_instance->WaitingMappingRead_TX[chip->ChannelID].size() > 0) {
					q = &_my_instance->WaitingMappingRead_TX[chip->ChannelID];
				} else if (_my_instance->WaitingReadTX[chip->ChannelID].size() > 0) {
					q = &_my_instance->WaitingReadTX[chip->ChannelID];
				} else if (_my_instance->WaitingGCRead_TX[chip->ChannelID].size() > 0) {
					q = &_my_instance->WaitingGCRead_TX[chip->ChannelID];
				}

				if (q->size() > 0) {
					auto waitingTR = q->front().transaction_;
					q->pop_front();
					_my_instance->transfer_read_data_from_chip(chipBKE, dieBKE, waitingTR);
				}
			}
			break;
		case CMD_READ_PAGE_COPYBACK:
		case CMD_READ_PAGE_COPYBACK_MULTIPLANE:
			ERRO("Copyback Is not supported in AIMP.");
			break;
		case CMD_PROGRAM_PAGE:
		case CMD_PROGRAM_PAGE_MULTIPLANE:
		case CMD_PROGRAM_PAGE_COPYBACK:
		case CMD_PROGRAM_PAGE_COPYBACK_MULTIPLANE:
			ERRO("Program is not supported in AIMP.");
			break;
		default:
			ERRO("Unknown command code specified for NVM_PHY_ONFI_NVDDR2!");
			break;
		}

		if (_my_instance->channels[chip->ChannelID]->GetStatus() == BusChannelStatus::IDLE) {
			_my_instance->broadcastChannelIdleSignal(chip->ChannelID);
		} else if (chipBKE->Status == ChipStatus::IDLE)
			_my_instance->broadcastChipIdleSignal(chip);
	}

	void NVM_PHY_ONFI_NVDDR2::handle_ready_signal_from_chip(NVM::FlashMemory::Flash_Chip* chip, NVM::FlashMemory::Flash_Command* command)
	{
		ChipBookKeepingEntry *chipBKE = &_my_instance->bookKeepingTable[chip->ChannelID][chip->ChipID];
		DieBookKeepingEntry *dieBKE = &(chipBKE->Die_book_keeping_records[command->Address[0].DieID]);
		bool dieActiveCommandEnd = (command->isSubCommand == false) || (command->isSubCommand == true && command->parentCommand->nrSubCommands == 0);

		if (command->IsAIMP_Read) {
			handle_ready_signal_from_chip_AIMP(chip, command);
			return;
		}

		std::list<NVM_Transaction_Flash *> tobroadcast;

		switch (command->CommandCode)
		{
		case CMD_READ_PAGE:
		case CMD_READ_PAGE_MULTIPLANE:
			DEBUG("Chip " << chip->ChannelID << ", " << chip->ChipID << ": finished  read command")
			assert(dieActiveCommandEnd == true);
			if (dieActiveCommandEnd) {
				chipBKE->No_of_active_dies--;
				if (chipBKE->No_of_active_dies == 0)//After finishing the last command, the chip state is changed
					chipBKE->Status = ChipStatus::WAIT_FOR_DATA_OUT;
				for (auto t : dieBKE->ActiveTransactions) {
					copy_read_data_to_transaction((NVM_Transaction_Flash_RD*)t, dieBKE->ActiveCommand);
				}
			}

			for (std::list<NVM_Transaction_Flash*>::iterator it = dieBKE->ActiveTransactions.begin();
				it != dieBKE->ActiveTransactions.end(); it++)
			{
				if (command->isSubCommand && (*it)->Address.PlaneID != command->SubCommandAddress.PlaneID) {
					continue;
				}
				chipBKE->WaitingReadTXCount++;
				if (_my_instance->channels[chip->ChannelID]->GetStatus() == BusChannelStatus::IDLE)
					_my_instance->transfer_read_data_from_chip(chipBKE, dieBKE, (*it));
				else
				{
					switch ((*it)->Source)
					{
					case Transaction_Source_Type::CACHE:
					case Transaction_Source_Type::USERIO:
					case Transaction_Source_Type::REPAIR:
						_my_instance->WaitingReadTX[chip->ChannelID].push_back((*it));
						break;
					case Transaction_Source_Type::GC_WL:
						_my_instance->WaitingGCRead_TX[chip->ChannelID].push_back((*it));
						break;
					case Transaction_Source_Type::MAPPING:
						_my_instance->WaitingMappingRead_TX[chip->ChannelID].push_back((*it));
						break;
					default:
						ERRO("Unknown transaction source type specified for NVM_PHY_ONFI_NVDDR2!")
					}
				}
			}

			if (command->isSubCommand) {
				delete command;
			}
			break;
		case CMD_READ_PAGE_COPYBACK:
		case CMD_READ_PAGE_COPYBACK_MULTIPLANE:
		{
			// TODO: copyback write implementation
			{
				chipBKE->No_of_active_dies--;
				if (chipBKE->No_of_active_dies == 0)
					chipBKE->Status = ChipStatus::WAIT_FOR_COPYBACK_CMD;

				auto gc_tran = dieBKE->mrow_copyback_tx;
				if (!gc_tran->reada_executed) {
					gc_tran->reada_executed = true;
					// transfer mrow fisrt read data out if neccessary
					std::vector<NVM_Transaction_Flash_Copyback_WR *> to_move;
					for (auto &t : gc_tran->mrow_ops_a) {
						if (!t->readout) continue;
						chipBKE->WaitingReadTXCount++;
						switch (dieBKE->ActiveTransactions.front()->Source)
						{
						case Transaction_Source_Type::GC_WL:
							_my_instance->WaitingGCRead_TX[chip->ChannelID].push_back(t);
							break;
						default:
							ERRO("Copyback read should be GC_WL type.");
						}
						to_move.push_back(t);
					}
					for (auto t : to_move) {
						gc_tran->mrow_ops_a.remove(t);
					}
					// replace active transactions with mrow b.
					dieBKE->ActiveTransactions.clear();
					dieBKE->ActiveCommand->Address.clear();
					dieBKE->ActiveCommand->Meta_data.clear();
					for (auto &it: gc_tran->mrow_ops_b) {
						it->STAT_wait_time = Simulator->Time() - it->Issue_time;
						dieBKE->ActiveTransactions.push_back(it);
						dieBKE->ActiveCommand->Address.push_back(it->Address);
						NVM::FlashMemory::PageMetadata metadata;
						metadata.LPA = it->LPA;
						dieBKE->ActiveCommand->Meta_data.push_back(metadata);
					}

					if (dieBKE->ActiveTransactions.size() > 1) {
						Stats::IssuedMultiplaneCopybackReadCMD++;
						dieBKE->ActiveCommand->CommandCode = CMD_READ_PAGE_COPYBACK_MULTIPLANE;
					} else {
						Stats::IssuedCopybackReadCMD++;
						dieBKE->ActiveCommand->CommandCode = CMD_READ_PAGE_COPYBACK;
					}

					for (auto &it : dieBKE->ActiveTransactions) {
						it->STAT_transfer_time += _my_instance->channels[chip->ChannelID]->ReadCommandTime(dieBKE->ActiveTransactions.size());
					}

					if (_my_instance->channels[chip->ChannelID]->GetStatus() == BusChannelStatus::BUSY) {
						_my_instance->WaitingCopybackReads[chip->ChannelID].push_back(dieBKE);
					} else {
						chip->StartCMDXfer();
						chipBKE->Status = ChipStatus::CMD_IN;

						Simulator->Register_sim_event(Simulator->Time() + _my_instance->channels[chip->ChannelID]->ReadCommandTime(_my_instance->plane_no_per_die), _my_instance, dieBKE, (int)NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED);
						chipBKE->OngoingDieCMDTransfers.push(dieBKE);
						_my_instance->channels[chip->ChannelID]->SetStatus(BusChannelStatus::BUSY, chip);

						dieBKE->Expected_finish_time = Simulator->Time() + _my_instance->channels[chip->ChannelID]->ProgramCommandTime(_my_instance->plane_no_per_die) + chip->Get_command_execution_latency(dieBKE->ActiveCommand->CommandCode, dieBKE->ActiveCommand->Address[0].PageID);
						if (chipBKE->Expected_command_exec_finish_time < dieBKE->Expected_finish_time) chipBKE->Expected_command_exec_finish_time = dieBKE->Expected_finish_time;
					}
				} else if (!gc_tran->readb_executed) {
					// this is second read or mrow only has one read.
					gc_tran->readb_executed = true;

					// replace active transactions with mrow write transactions.
					dieBKE->ActiveTransactions.clear();
					dieBKE->ActiveCommand->Address.clear();
					dieBKE->ActiveCommand->Meta_data.clear();

					for (auto &it: gc_tran->mrow_ops_a) {
						if (it->readout) continue;
						dieBKE->ActiveTransactions.push_back(it);
						dieBKE->ActiveCommand->Address.push_back(it->Address);
						NVM::FlashMemory::PageMetadata metadata;
						metadata.LPA = it->LPA;
						metadata.copyback_times = it->copyback_times + 1;
						dieBKE->ActiveCommand->Meta_data.push_back(metadata);
					}
					for (auto &it: gc_tran->mrow_ops_b) {
						it->STAT_wait_time = Simulator->Time() - it->Issue_time;
						dieBKE->ActiveTransactions.push_back(it);
						dieBKE->ActiveCommand->Address.push_back(it->Address);
						NVM::FlashMemory::PageMetadata metadata;
						metadata.LPA = it->LPA;
						metadata.copyback_times = it->copyback_times + 1;
						dieBKE->ActiveCommand->Meta_data.push_back(metadata);
					}
					assert(dieBKE->ActiveTransactions.size() == _my_instance->plane_no_per_die * Device_Parameter_Set::SubpagesPerPage);

					if (dieBKE->ActiveTransactions.size() > 1) {
						Stats::IssuedMultiplaneCopybackProgramCMD++;
						dieBKE->ActiveCommand->CommandCode = CMD_PROGRAM_PAGE_COPYBACK_MULTIPLANE;
					} else {
						Stats::IssuedCopybackProgramCMD++;
						dieBKE->ActiveCommand->CommandCode = CMD_PROGRAM_PAGE_COPYBACK;
					}

					for (auto &it : dieBKE->ActiveTransactions) {
						it->STAT_transfer_time += _my_instance->channels[chip->ChannelID]->ProgramCommandTime(_my_instance->plane_no_per_die);
					}

					if (_my_instance->channels[chip->ChannelID]->GetStatus() == BusChannelStatus::BUSY) {
						_my_instance->WaitingCopybackWrites[chip->ChannelID].push_back(dieBKE);
					} else {
						chip->StartCMDXfer();
						chipBKE->Status = ChipStatus::CMD_IN;
						assert(chipBKE->OngoingDieCMDTransfers.size() == 0);
						Simulator->Register_sim_event(Simulator->Time() + _my_instance->channels[chip->ChannelID]->ProgramCommandTime(_my_instance->plane_no_per_die), _my_instance, dieBKE, (int)NVDDR2_SimEventType::PROGRAM_COPYBACK_CMD_ADDR_TRANSFERRED);
						chipBKE->OngoingDieCMDTransfers.push(dieBKE);
						_my_instance->channels[chip->ChannelID]->SetStatus(BusChannelStatus::BUSY, chip);

						dieBKE->Expected_finish_time = Simulator->Time() + _my_instance->channels[chip->ChannelID]->ProgramCommandTime(_my_instance->plane_no_per_die) + chip->Get_command_execution_latency(dieBKE->ActiveCommand->CommandCode, dieBKE->ActiveCommand->Address[0].PageID);
						if (chipBKE->Expected_command_exec_finish_time < dieBKE->Expected_finish_time) chipBKE->Expected_command_exec_finish_time = dieBKE->Expected_finish_time;
					}
				} else {
					ERRO("Read a and b are both executed. It should be a write.");
				}
			}
			break;
		}
		case CMD_PROGRAM_PAGE:
		case CMD_PROGRAM_PAGE_MULTIPLANE:
		case CMD_PROGRAM_PAGE_COPYBACK:
		case CMD_PROGRAM_PAGE_COPYBACK_MULTIPLANE:
		{
			DEBUG("Chip " << chip->ChannelID << ", " << chip->ChipID << ": finished program command")
			{
				assert(dieBKE->ActiveTransactions.front()->Type == Transaction_Type::WRITE);
				auto t = static_cast<NVM_Transaction_Flash_WR*>(dieBKE->ActiveTransactions.front());
				if(t->ExecutionMode == WriteExecutionModeType::COPYBACK) {
					chip->PB_TXNS--;
					chip->CB_TXNS--;
					assert(chip->PB_TXNS == 0);
					assert(chip->CB_TXNS == 0);
				} else {
					chip->PB_TXNS--;
					assert(chip->PB_TXNS == 0);
				}
			}
			chipBKE->No_of_active_dies--;
			if (chipBKE->No_of_active_dies == 0 && chipBKE->WaitingReadTXCount == 0)
				chipBKE->Status = ChipStatus::IDLE;
			else {
				chipBKE->Status = ChipStatus::WAIT_FOR_PAIRTY_OUT_IN_COPYBACK;
			}
			if (chipBKE->Status == ChipStatus::IDLE)
				if (chipBKE->HasSuspend) {
					assert(false);
					_my_instance->send_resume_command_to_chip(chip, chipBKE);
				}

			tobroadcast = dieBKE->ActiveTransactions;
			auto cmd_meta = command->Meta_data;
			dieBKE->ActiveTransactions.clear();
			dieBKE->ClearCommand();
			int i = 0;
			for (auto t : tobroadcast) {
				((NVM_Transaction_Flash_WR*)(t))->Content = cmd_meta[i++].LPA;
			}

			//Since the time required to send the resume command is very small, we ignore it
			break;
		}
		case CMD_ERASE_BLOCK:
		case CMD_ERASE_BLOCK_MULTIPLANE:
			DEBUG("Chip " << chip->ChannelID << ", " << chip->ChipID << ": finished erase command")
			for (std::list<NVM_Transaction_Flash*>::iterator it = dieBKE->ActiveTransactions.begin();
				it != dieBKE->ActiveTransactions.end(); it++)
				_my_instance->broadcastTransactionServicedSignal(*it);
			dieBKE->ActiveTransactions.clear();
			dieBKE->ClearCommand();

			chipBKE->No_of_active_dies--;
			if (chipBKE->No_of_active_dies == 0 && chipBKE->WaitingReadTXCount == 0)
				chipBKE->Status = ChipStatus::IDLE;
			//Since the time required to send the resume command is very small, we ignore it
			if (chipBKE->Status == ChipStatus::IDLE)
				if (chipBKE->HasSuspend)
					_my_instance->send_resume_command_to_chip(chip, chipBKE);
			break;
		default:
			ERRO("Unknown command code specified for NVM_PHY_ONFI_NVDDR2!");
			break;
		}

		if (chip->cache_cmd_txns.size() && chipBKE->No_of_active_dies == 0 && chip->cache_command_in_cmd_in == false) {
			MQSimEngine::Sim_Event* ev = new MQSimEngine::Sim_Event(Simulator->Time(), _my_instance, dieBKE, (int)NVDDR2_SimEventType::EXECUTE_COMMAND_FROM_CACHE);
			_my_instance->Execute_simulator_event(ev);
		}

		if (tobroadcast.size() > 0) {
			for (auto t : tobroadcast) {
				_my_instance->broadcastTransactionServicedSignal(t);
			}
		}

		if (_my_instance->channels[chip->ChannelID]->GetStatus() == BusChannelStatus::IDLE) {
			_my_instance->broadcastChannelIdleSignal(chip->ChannelID);
		} else if (chipBKE->Status == ChipStatus::IDLE)
			_my_instance->broadcastChipIdleSignal(chip);
	}

	inline void NVM_PHY_ONFI_NVDDR2::transfer_read_data_from_chip(ChipBookKeepingEntry* chipBKE, DieBookKeepingEntry* dieBKE, NVM_Transaction_Flash* tr)
	{
		if (tr->Source == Transaction_Source_Type::GC_WL || tr->Source == Transaction_Source_Type::COPYBACK_TRANSFER) {
			Stats::total_gc_xfer_bytes += tr->real_transfer_bytes;
		}
		// Specical case for copyback transfer for parity computation
		if (Device_Parameter_Set::use_rain) {
			if (tr->Source == Transaction_Source_Type::COPYBACK_TRANSFER) {
				dieBKE->ActiveTransfer = tr;
				channels[tr->Address.ChannelID]->Chips[tr->Address.ChipID]->StartDataOutXfer();
				chipBKE->Status = ChipStatus::DATA_OUT;
				
				sim_time_type STAT_transfer_time = NVDDR2DataOutTransferTime(tr->real_transfer_bytes);
				Simulator->Register_sim_event(Simulator->Time() + STAT_transfer_time, this, (dieBKE->Is_AIMP_On() ? (void*)(&dieBKE->pbkes_in_AIMP[tr->Address.PlaneID]) : (void*)dieBKE), (int)(dieBKE->Is_AIMP_On() ? NVDDR2_SimEventType::READ_DATA_TRANSFERRED_AIMP : NVDDR2_SimEventType::READ_DATA_TRANSFERRED));

				tr->STAT_transfer_time += STAT_transfer_time;
				channels[tr->Address.ChannelID]->SetStatus(BusChannelStatus::BUSY, channels[tr->Address.ChannelID]->Chips[tr->Address.ChipID]);
				return;
			}
		}
		dieBKE->ActiveTransfer = tr;
		if (dieBKE->Is_AIMP_On()) {
			dieBKE->pbkes_in_AIMP[tr->Address.PlaneID].ActiveTransaction = tr;
		}
		channels[tr->Address.ChannelID]->Chips[tr->Address.ChipID]->StartDataOutXfer();
		chipBKE->Status = ChipStatus::DATA_OUT;

		bool Is_Repair_Read = dieBKE->Is_AIMP_On() && ((NVM_Transaction_Flash_RD*)tr)->Source == Transaction_Source_Type::REPAIR;

		if (Is_Repair_Read) {
			// if source_transaction_torepair is null, it means that the source txn is serviced by direct read.
			if (((NVM_Transaction_Flash_Repair_RD*)tr)->source_transaction_torepair && ((NVM_Transaction_Flash_Repair_RD*)tr)->source_transaction_torepair->serv_src != SERVICE_SOURCE::FLASH) {
				auto src_txn = ((NVM_Transaction_Flash_Repair_RD*)tr)->source_transaction_torepair;
				// We only remove elements from wait_repair_read_transaction_queue when (1) before issue a read command (2) after servicing a read transaction. So, to know if we are processing the last repair of a user read, we need another counter.
				src_txn->ongoing_repair_txn_counter--;
				if (src_txn->ongoing_repair_txn_counter == 0) {
					((NVM_Transaction_Flash_Repair_RD*)tr)->Is_Last_Repair_Transaction = true;
				}
			}
		}

		sim_time_type STAT_transfer_time = NVDDR2DataOutTransferTime(tr->real_transfer_bytes);
		if (Device_Parameter_Set::gc_ignore_transfer && tr->Source != Transaction_Source_Type::USERIO && tr->Source != Transaction_Source_Type::CACHE) {
			STAT_transfer_time = 1;
		}

		// There is no need to transfer repair data if the source transaction is issued/completed by direct read.
		if (Is_Repair_Read && ((NVM_Transaction_Flash_Repair_RD*)tr)->source_transaction_torepair && ((NVM_Transaction_Flash_Repair_RD*)tr)->source_transaction_torepair->serv_src == SERVICE_SOURCE::FLASH) {
			STAT_transfer_time = 0;
		}

		Simulator->Register_sim_event(Simulator->Time() + STAT_transfer_time,
			this, (dieBKE->Is_AIMP_On() ? (void*)(&dieBKE->pbkes_in_AIMP[tr->Address.PlaneID]) : (void*)dieBKE), (int)(dieBKE->Is_AIMP_On() ? NVDDR2_SimEventType::READ_DATA_TRANSFERRED_AIMP : NVDDR2_SimEventType::READ_DATA_TRANSFERRED));

		tr->STAT_transfer_time += STAT_transfer_time;
		channels[tr->Address.ChannelID]->SetStatus(BusChannelStatus::BUSY, channels[tr->Address.ChannelID]->Chips[tr->Address.ChipID]);
	}

	void NVM_PHY_ONFI_NVDDR2::perform_interleaved_cmd_data_transfer(NVM::FlashMemory::Flash_Chip* chip, DieBookKeepingEntry* bookKeepingEntry)
	{
		ONFI_Channel_NVDDR2* target_channel = channels[bookKeepingEntry->ActiveTransactions.front()->Address.ChannelID];
		/*if (target_channel->Status == BusChannelStatus::BUSY)
			PRINT_ERROR("Requesting communication on a busy bus!")*/

		switch (bookKeepingEntry->ActiveTransactions.front()->Type)
		{
			case Transaction_Type::READ:
				chip->StartCMDXfer();
				bookKeepingTable[chip->ChannelID][chip->ChipID].Status = ChipStatus::CMD_IN;
				if (bookKeepingEntry->Is_AIMP_On()) {
					/* FIXME: In AIMP mode, we force DieBookKeepingEntry* to PlaneBookKeepingEntry* to do the trick. It should be processed in an elegant way. */
					Simulator->Register_sim_event(Simulator->Time() + bookKeepingEntry->DieInterleavedTime,
						this, bookKeepingEntry, (int)NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED_AIMP);
				} else {
					Simulator->Register_sim_event(Simulator->Time() + bookKeepingEntry->DieInterleavedTime,
						this, bookKeepingEntry, (int)NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED);
				}
				break;
			case Transaction_Type::WRITE:
				if (((NVM_Transaction_Flash_WR*)bookKeepingEntry->ActiveTransactions.front())->RelatedRead == NULL) {
					chip->StartCMDDataInXfer();
					bookKeepingTable[chip->ChannelID][chip->ChipID].Status = ChipStatus::CMD_DATA_IN;
					Simulator->Register_sim_event(Simulator->Time() + bookKeepingEntry->DieInterleavedTime,
						this, bookKeepingEntry, (int)NVDDR2_SimEventType::PROGRAM_CMD_ADDR_DATA_TRANSFERRED);
				} else {
					chip->StartCMDXfer();
					bookKeepingTable[chip->ChannelID][chip->ChipID].Status = ChipStatus::CMD_IN;
					Simulator->Register_sim_event(Simulator->Time() + bookKeepingEntry->DieInterleavedTime, this,
						bookKeepingEntry, (int)NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED);
				}
				break;
			case Transaction_Type::ERASE:
				chip->StartCMDXfer();
				bookKeepingTable[chip->ChannelID][chip->ChipID].Status = ChipStatus::CMD_IN;
				Simulator->Register_sim_event(Simulator->Time() + bookKeepingEntry->DieInterleavedTime,
					this, bookKeepingEntry, (int)NVDDR2_SimEventType::ERASE_SETUP_COMPLETED);
				break;
			default:
				PRINT_ERROR("NVMController_NVDDR2: Uknown flash transaction type!")
		}
		target_channel->SetStatus(BusChannelStatus::BUSY, chip);
	}

	void NVM_PHY_ONFI_NVDDR2::perform_interleaved_AIMP_cmd_data_transfer(NVM::FlashMemory::Flash_Chip* chip, PlaneBookKeepingEntryInAIMP* bookKeepingEntry, sim_time_type dieInterleavedTime)
	{
		ONFI_Channel_NVDDR2* target_channel = channels[bookKeepingEntry->ActiveTransaction->Address.ChannelID];
		/*if (target_channel->Status == BusChannelStatus::BUSY)
			PRINT_ERROR("Requesting communication on a busy bus!")*/

		switch (bookKeepingEntry->ActiveTransaction->Type)
		{
			case Transaction_Type::READ:
				chip->StartCMDXfer();
				bookKeepingTable[chip->ChannelID][chip->ChipID].Status = ChipStatus::CMD_IN;
				Simulator->Register_sim_event(Simulator->Time() + dieInterleavedTime, this, bookKeepingEntry, (int)NVDDR2_SimEventType::READ_CMD_ADDR_TRANSFERRED_AIMP);
				break;
			case Transaction_Type::WRITE:
			case Transaction_Type::ERASE:
				ERRO("Write and Erase are not supported in AIMP mode.");
				break;
			default:
				PRINT_ERROR("NVMController_NVDDR2: Uknown flash transaction type!")
		}
		target_channel->SetStatus(BusChannelStatus::BUSY, chip);
	}

	inline void NVM_PHY_ONFI_NVDDR2::send_resume_command_to_chip(NVM::FlashMemory::Flash_Chip* chip, ChipBookKeepingEntry* chipBKE)
	{
		//DEBUG2("Chip " << chip->ChannelID << ", " << chip->ChipID << ": resume command " )
		for (unsigned int i = 0; i < die_no_per_chip; i++) {
			DieBookKeepingEntry *dieBKE = &chipBKE->Die_book_keeping_records[i];
			//Since the time required to send the resume command is very small, MQSim ignores it to simplify the simulation
			dieBKE->PrepareResume();
			chipBKE->PrepareResume();
			chip->Resume(dieBKE->ActiveCommand->Address[0].DieID);
			switch (dieBKE->ActiveCommand->CommandCode) {
				case CMD_READ_PAGE:
				case CMD_READ_PAGE_MULTIPLANE:
				case CMD_READ_PAGE_COPYBACK:
				case CMD_READ_PAGE_COPYBACK_MULTIPLANE:
					chipBKE->Status = ChipStatus::READING;
					break;
				case CMD_PROGRAM_PAGE:
				case CMD_PROGRAM_PAGE_MULTIPLANE:
				case CMD_PROGRAM_PAGE_COPYBACK:
				case CMD_PROGRAM_PAGE_COPYBACK_MULTIPLANE:
					chipBKE->Status = ChipStatus::WRITING;
					break;
				case CMD_ERASE_BLOCK:
				case CMD_ERASE_BLOCK_MULTIPLANE:
					chipBKE->Status = ChipStatus::ERASING;
					break;
			}

		}
	}
}


