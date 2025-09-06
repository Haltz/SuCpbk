#include "TSU_OutofOrder.h"

#include "Device_Parameter_Set.h"


namespace SSD_Components
{

TSU_OutOfOrder::TSU_OutOfOrder(const sim_object_id_type &id, FTL *ftl, NVM_PHY_ONFI_NVDDR2 *NVMController, unsigned int ChannelCount, unsigned int chip_no_per_channel,
							   unsigned int DieNoPerChip, unsigned int PlaneNoPerDie,
							   sim_time_type WriteReasonableSuspensionTimeForRead,
							   sim_time_type EraseReasonableSuspensionTimeForRead,
							   sim_time_type EraseReasonableSuspensionTimeForWrite,
							   bool EraseSuspensionEnabled, bool ProgramSuspensionEnabled, bool IRA_Command_Combination,
							   bool QuickTransfer)
	: TSU_Base(id, ftl, NVMController, Flash_Scheduling_Type::OUT_OF_ORDER, ChannelCount, chip_no_per_channel, DieNoPerChip, PlaneNoPerDie,
			   EraseSuspensionEnabled, ProgramSuspensionEnabled, WriteReasonableSuspensionTimeForRead, EraseReasonableSuspensionTimeForRead, EraseReasonableSuspensionTimeForWrite, IRA_Command_Combination, QuickTransfer)
{
	INFO("REQ ALIGNMENT: " << std::to_string(Device_Parameter_Set::SchedulerForRequestAlignment));
	UserReadTRQueue = new Flash_Transaction_Queue ***[channel_count];
	UserWriteTRQueue = new Flash_Transaction_Queue ***[channel_count];
	GCReadTRQueue = new Flash_Transaction_Queue ***[channel_count];
	GCWriteTRQueue = new Flash_Transaction_Queue ***[channel_count];
	GCEraseTRQueue = new Flash_Transaction_Queue ***[channel_count];
	MappingReadTRQueue = new Flash_Transaction_Queue ***[channel_count];
	MappingWriteTRQueue = new Flash_Transaction_Queue ***[channel_count];
	RepairReadTRQueue = new Flash_Transaction_Queue ***[channel_count];
	for (unsigned int channelID = 0; channelID < channel_count; channelID++)
	{
		UserReadTRQueue[channelID] = new Flash_Transaction_Queue **[chip_no_per_channel];
		UserWriteTRQueue[channelID] = new Flash_Transaction_Queue **[chip_no_per_channel];
		GCReadTRQueue[channelID] = new Flash_Transaction_Queue **[chip_no_per_channel];
		GCWriteTRQueue[channelID] = new Flash_Transaction_Queue **[chip_no_per_channel];
		GCEraseTRQueue[channelID] = new Flash_Transaction_Queue **[chip_no_per_channel];
		MappingReadTRQueue[channelID] = new Flash_Transaction_Queue **[chip_no_per_channel];
		MappingWriteTRQueue[channelID] = new Flash_Transaction_Queue **[chip_no_per_channel];
		RepairReadTRQueue[channelID] = new Flash_Transaction_Queue **[chip_no_per_channel];
		for (unsigned int chip_cntr = 0; chip_cntr < chip_no_per_channel; chip_cntr++)
		{
			UserReadTRQueue[channelID][chip_cntr] = new Flash_Transaction_Queue *[die_no_per_chip];
			UserWriteTRQueue[channelID][chip_cntr] = new Flash_Transaction_Queue *[die_no_per_chip];
			GCReadTRQueue[channelID][chip_cntr] = new Flash_Transaction_Queue *[die_no_per_chip];
			GCWriteTRQueue[channelID][chip_cntr] = new Flash_Transaction_Queue *[die_no_per_chip];
			GCEraseTRQueue[channelID][chip_cntr] = new Flash_Transaction_Queue *[die_no_per_chip];
			MappingReadTRQueue[channelID][chip_cntr] = new Flash_Transaction_Queue *[die_no_per_chip];
			MappingWriteTRQueue[channelID][chip_cntr] = new Flash_Transaction_Queue *[die_no_per_chip];
			RepairReadTRQueue[channelID][chip_cntr] = new Flash_Transaction_Queue *[die_no_per_chip];

			for (unsigned int dieID = 0; dieID < die_no_per_chip; dieID++)
			{
				UserReadTRQueue[channelID][chip_cntr][dieID] = new Flash_Transaction_Queue[plane_no_per_die];
				UserWriteTRQueue[channelID][chip_cntr][dieID] = new Flash_Transaction_Queue[plane_no_per_die];
				GCReadTRQueue[channelID][chip_cntr][dieID] = new Flash_Transaction_Queue[plane_no_per_die];
				GCWriteTRQueue[channelID][chip_cntr][dieID] = new Flash_Transaction_Queue[plane_no_per_die];
				GCEraseTRQueue[channelID][chip_cntr][dieID] = new Flash_Transaction_Queue[plane_no_per_die];
				MappingReadTRQueue[channelID][chip_cntr][dieID] = new Flash_Transaction_Queue[plane_no_per_die];
				MappingWriteTRQueue[channelID][chip_cntr][dieID] = new Flash_Transaction_Queue[plane_no_per_die];
				RepairReadTRQueue[channelID][chip_cntr][dieID] = new Flash_Transaction_Queue[plane_no_per_die];

				for (unsigned int planeID = 0; planeID < plane_no_per_die; planeID++)
				{
					UserReadTRQueue[channelID][chip_cntr][dieID][planeID].Set_id("User_Read_TR_Queue @" + std::to_string(channelID) + " @" + std::to_string(chip_cntr) + " @" + std::to_string(dieID) + " @" + std::to_string(planeID));
					UserWriteTRQueue[channelID][chip_cntr][dieID][planeID].Set_id("User_Write_TR_Queue @" + std::to_string(channelID) + " @" + std::to_string(chip_cntr) + " @" + std::to_string(dieID) + " @" + std::to_string(planeID));
					GCReadTRQueue[channelID][chip_cntr][dieID][planeID].Set_id("GC_Read_TR_Queue @" + std::to_string(channelID) + " @" + std::to_string(chip_cntr) + " @" + std::to_string(dieID) + " @" + std::to_string(planeID));
					MappingReadTRQueue[channelID][chip_cntr][dieID][planeID].Set_id("Mapping_Read_TR_Queue @" + std::to_string(channelID) + " @" + std::to_string(chip_cntr) + " @" + std::to_string(dieID) + " @" + std::to_string(planeID));
					MappingWriteTRQueue[channelID][chip_cntr][dieID][planeID].Set_id("Mapping_Write_TR_Queue @" + std::to_string(channelID) + " @" + std::to_string(chip_cntr) + " @" + std::to_string(dieID) + " @" + std::to_string(planeID));
					GCWriteTRQueue[channelID][chip_cntr][dieID][planeID].Set_id("GC_Write_TR_Queue @" + std::to_string(channelID) + " @" + std::to_string(chip_cntr) + " @" + std::to_string(dieID) + " @" + std::to_string(planeID));
					GCEraseTRQueue[channelID][chip_cntr][dieID][planeID].Set_id("GC_Erase_TR_Queue @" + std::to_string(channelID) + " @" + std::to_string(chip_cntr) + " @" + std::to_string(dieID) + " @" + std::to_string(planeID));
					RepairReadTRQueue[channelID][chip_cntr][dieID][planeID].Set_id("Repair_TR_Queue @" + std::to_string(channelID) + " @" + std::to_string(chip_cntr) + " @" + std::to_string(dieID) + " @" + std::to_string(planeID));
				}
			}
		}
	}

	line_buffer = new std::pair<int, int> ***[channel_count];
	for (unsigned int channelID = 0; channelID < channel_count; channelID++)
	{
		line_buffer[channelID] = new std::pair<int, int> **[chip_no_per_channel];
		for (unsigned int chip_cntr = 0; chip_cntr < chip_no_per_channel; chip_cntr++)
		{
			line_buffer[channelID][chip_cntr] = new std::pair<int, int> *[die_no_per_chip];
			for (unsigned int dieID = 0; dieID < die_no_per_chip; dieID++)
			{
				line_buffer[channelID][chip_cntr][dieID] = new std::pair<int, int>[Device_Parameter_Set::Flash_Parameters.Block_No_Per_Plane];
				for (unsigned int blockID = 0; blockID < Device_Parameter_Set::Flash_Parameters.Block_No_Per_Plane; blockID++)
				{
					line_buffer[channelID][chip_cntr][dieID][blockID] = std::make_pair(0, 0);
				}
			}
		}
	}

	Out_of_order_execution = Device_Parameter_Set::Out_Of_Order_Execution;
	std::cout << "OUT OF ORDER SCHEDULER: " << (Device_Parameter_Set::Out_Of_Order_Execution ? "ENABLED" : "DISABLED") << std::endl;
}

TSU_OutOfOrder::~TSU_OutOfOrder()
{
	for (unsigned int channelID = 0; channelID < channel_count; channelID++) {
		for (unsigned int chipID = 0; chipID < chip_no_per_channel; chipID++) {
			for (unsigned int dieID = 0; dieID < die_no_per_chip; dieID++) {
				for (unsigned planeID = 0; planeID < plane_no_per_die; planeID++) {
					if (UserReadTRQueue[channelID][chipID][dieID][planeID].size() > 0) {
						WARN("TSU_OutOfOrder: UserReadTRQueue is not empty at the time of deletion! (" << channelID << ", " << chipID << ", " << dieID << ", " << planeID << ")");
					}
					if (UserWriteTRQueue[channelID][chipID][dieID][planeID].size() > 0) {
						WARN("TSU_OutOfOrder: UserWriteTRQueue is not empty at the time of deletion! (" << channelID << ", " << chipID << ", " << dieID << ", " << planeID << ")");
					}
					if (GCReadTRQueue[channelID][chipID][dieID][planeID].size() > 0) {
						WARN("TSU_OutOfOrder: GCReadTRQueue is not empty at the time of deletion! (" << channelID << ", " << chipID << ", " << dieID << ", " << planeID << ")");
					}
					if (GCWriteTRQueue[channelID][chipID][dieID][planeID].size() > 0) {
						WARN("TSU_OutOfOrder: GCWriteTRQueue is not empty at the time of deletion! (" << channelID << ", " << chipID << ", " << dieID << ", " << planeID << ")");
					}
					if (GCEraseTRQueue[channelID][chipID][dieID][planeID].size() > 0) {
						WARN("TSU_OutOfOrder: GCEraseTRQueue is not empty at the time of deletion! (" << channelID << ", " << chipID << ", " << dieID << ", " << planeID << ")");
					}
					if (MappingReadTRQueue[channelID][chipID][dieID][planeID].size() > 0) {
						WARN("TSU_OutOfOrder: MappingReadTRQueue is not empty at the time of deletion! (" << channelID << ", " << chipID << ", " << dieID << ", " << planeID << ")");
					}
					if (MappingWriteTRQueue[channelID][chipID][dieID][planeID].size() > 0) {
						WARN("TSU_OutOfOrder: MappingWriteTRQueue is not empty at the time of deletion! (" << channelID << ", " << chipID << ", " << dieID << ", " << planeID << ")");
					}
					if (RepairReadTRQueue[channelID][chipID][dieID][planeID].size() > 0) {
						WARN("TSU_OutOfOrder: RepairReadTRQueue is not empty at the time of deletion! (" << channelID << ", " << chipID << ", " << dieID << ", " << planeID << ")");
					}
				}
			}
		}
	}
	
	for (unsigned int channelID = 0; channelID < channel_count; channelID++) {
		for (unsigned int chip_cntr = 0; chip_cntr < chip_no_per_channel; chip_cntr++) {
			delete[] UserReadTRQueue[channelID][chip_cntr];
			delete[] UserWriteTRQueue[channelID][chip_cntr];
			delete[] GCReadTRQueue[channelID][chip_cntr];
			delete[] GCWriteTRQueue[channelID][chip_cntr];
			delete[] GCEraseTRQueue[channelID][chip_cntr];
			delete[] MappingReadTRQueue[channelID][chip_cntr];
			delete[] MappingWriteTRQueue[channelID][chip_cntr];
		}
		delete[] UserReadTRQueue[channelID];
		delete[] UserWriteTRQueue[channelID];
		delete[] GCReadTRQueue[channelID];
		delete[] GCWriteTRQueue[channelID];
		delete[] GCEraseTRQueue[channelID];
		delete[] MappingReadTRQueue[channelID];
		delete[] MappingWriteTRQueue[channelID];
	}
	delete[] UserReadTRQueue;
	delete[] UserWriteTRQueue;
	delete[] GCReadTRQueue;
	delete[] GCWriteTRQueue;
	delete[] GCEraseTRQueue;
	delete[] MappingReadTRQueue;
	delete[] MappingWriteTRQueue;

	for (unsigned int channelID = 0; channelID < channel_count; channelID++) {
		for (unsigned int chip_cntr = 0; chip_cntr < chip_no_per_channel; chip_cntr++) {
			for (unsigned int dieID = 0; dieID < die_no_per_chip; dieID++) {
				delete[] line_buffer[channelID][chip_cntr][dieID];
			}
			delete[] line_buffer[channelID][chip_cntr];
		}
		delete[] line_buffer[channelID];
	}

	INFO("ISSUED RECONSTRUCT: " << issued_recs_cnt << ", SERVICED RECONSTRUCT: " << serviced_recs_cnt << ", Unnecessary Read: " << unnecessary_read);
}

void TSU_OutOfOrder::Start_simulation()
{
	TSU_Base::Start_simulation();
}

void TSU_OutOfOrder::Validate_simulation_config()
{
}

void TSU_OutOfOrder::Execute_simulator_event(MQSimEngine::Sim_Event *event)
{
	TSU_Base::Execute_simulator_event(event);

	NVM_Transaction_Flash *transaction = (NVM_Transaction_Flash *)event->Parameters;
	switch ((TSU_EventType)event->Type)
	{
	case TSU_EventType::SERVICED_FROM_PARAWRITE_BUFFER:
		_NVMController->ImmidiatelyServiceTransaction(transaction);
		break;
	default:
		ERRO("TSU_OutOfOrder: Unknown TSU event type!");
		break;
	}
}

void TSU_OutOfOrder::Report_results_in_XML(std::string name_prefix, Utils::XmlWriter &xmlwriter)
{
	name_prefix = name_prefix + ".TSU";
	xmlwriter.Write_open_tag(name_prefix);

	TSU_Base::Report_results_in_XML(name_prefix, xmlwriter);

	for (unsigned int channelID = 0; channelID < channel_count; channelID++)
	{
		for (unsigned int chip_cntr = 0; chip_cntr < chip_no_per_channel; chip_cntr++)
		{
			for (unsigned int dieID = 0; dieID < die_no_per_chip; dieID++)
			{
				for (unsigned int planeID = 0; planeID < die_no_per_chip * plane_no_per_die; planeID++)
				{
					UserReadTRQueue[channelID][chip_cntr][dieID][planeID].Report_results_in_XML(name_prefix + ".User_Read_TR_Queue", xmlwriter);
					UserWriteTRQueue[channelID][chip_cntr][dieID][planeID].Report_results_in_XML(name_prefix + ".User_Write_TR_Queue", xmlwriter);
					MappingReadTRQueue[channelID][chip_cntr][dieID][planeID].Report_results_in_XML(name_prefix + ".Mapping_Read_TR_Queue", xmlwriter);
					MappingWriteTRQueue[channelID][chip_cntr][dieID][planeID].Report_results_in_XML(name_prefix + ".Mapping_Write_TR_Queue", xmlwriter);
					GCReadTRQueue[channelID][chip_cntr][dieID][planeID].Report_results_in_XML(name_prefix + ".GC_Read_TR_Queue", xmlwriter);
					GCWriteTRQueue[channelID][chip_cntr][dieID][planeID].Report_results_in_XML(name_prefix + ".GC_Write_TR_Queue", xmlwriter);
					GCEraseTRQueue[channelID][chip_cntr][dieID][planeID].Report_results_in_XML(name_prefix + ".GC_Erase_TR_Queue", xmlwriter);
				}
			}
		}
	}

	xmlwriter.Write_close_tag();
}

void TSU_OutOfOrder::Process_Transaction_Failure(NVM_Transaction_Flash *failed_transaction)
{
	if (failed_transaction->Type != Transaction_Type::READ) {
		ERRO("TSU_OutOfOrder: Only read transactions can be failed in this TSU!");
	}
	NVM_Transaction_Flash_RD *fr = static_cast<NVM_Transaction_Flash_RD*>(failed_transaction);
	// If the transaction is repair transaction, it should be not failed and repaired by RAID again.
	if (fr->serv_src == SERVICE_SOURCE::RAID && fr->Source != Transaction_Source_Type::REPAIR) {
		RAID_Construct(fr);
	} else {
		ERRO("TSU_OutOfOrder: Unknown service source / is repair for a failed transaction!");
	}
}

void TSU_OutOfOrder::RAID_Construct(NVM_Transaction_Flash_RD* transaction)
{
	auto addr = transaction->Address;
	auto rgid = ftl->PlaneID_To_RAIN_GroupID[addr.ChannelID][addr.ChipID][addr.DieID][addr.PlaneID];
	auto rg = ftl->RAIN_Group_Instances[rgid];
	transaction->total_repair_txn_counter = ftl->RAIN_Stripe_Size() - 1;
	transaction->ongoing_repair_txn_counter = ftl->RAIN_Stripe_Size() - 1;
	for (auto p : rg.plane_vector) {
		if (p.channel_id == addr.ChannelID && p.chip_id == addr.ChipID && p.die_id == addr.DieID && p.plane_id == addr.PlaneID) {
			continue;
		}
		NVM::FlashMemory::Physical_Page_Address ppa(p.channel_id, p.chip_id, p.die_id, p.plane_id, addr.BlockID, addr.PageID);
		NVM_Transaction_Flash_Repair_RD *repair_rd = new NVM_Transaction_Flash_Repair_RD(
			Transaction_Source_Type::REPAIR, transaction->Stream_id, Device_Parameter_Set::Flash_Parameters.Page_Capacity, 0,
			ftl->Address_Mapping_Unit->Convert_address_to_ppa(ppa), nullptr, 0, nullptr, (1ULL << (Device_Parameter_Set::Flash_Parameters.Page_Capacity / SECTOR_SIZE_IN_BYTE)) - 1, Simulator->Time());

		repair_rd->Data_and_metadata_size_in_byte = Device_Parameter_Set::Flash_Parameters.Page_Capacity + Device_Parameter_Set::Flash_Parameters.Page_Metadat_Capacity;

		repair_rd->Address = ppa;
		repair_rd->source_transaction_torepair = transaction;

		transaction->wait_repair_read_transactions.push_back(repair_rd);

		UserReadTRQueue[p.channel_id][p.chip_id][p.die_id][p.plane_id].push_back(repair_rd);
		ftl->BlockManager->Read_transaction_issued(repair_rd->Address);
	}
}

void TSU_OutOfOrder::insert_read_for_alignment(Flash_Transaction_Queue* queue, NVM_Transaction_Flash* transaction)
{
	return;
}

void TSU_OutOfOrder::Schedule()
{
	opened_scheduling_reqs--;
	if (opened_scheduling_reqs > 0)
	{
		return;
	}

	if (opened_scheduling_reqs < 0)
	{
		PRINT_ERROR("TSU_OutOfOrder: Illegal status!");
	}

	if (transaction_receive_slots.size() == 0)
	{
		return;
	}

	for (std::list<NVM_Transaction_Flash *>::iterator it = transaction_receive_slots.begin(); it != transaction_receive_slots.end(); it++)
	{
		NVM::FlashMemory::Physical_Page_Address pageaddr;
		PPA_type page_ppa;
		switch ((*it)->Type)
		{
		case Transaction_Type::READ:
			CountPageTypeReadAccess(*it);
			pageaddr = (*it)->Address;
			pageaddr.SubpageID = 0; // remove subpage part.
			page_ppa = ftl->Address_Mapping_Unit->Convert_address_to_ppa(pageaddr);
			if (read_access_merge_pool.find(page_ppa) != read_access_merge_pool.end()) {
				auto addr1 = (*it)->Address, addr2 = read_access_merge_pool.at(page_ppa)->Address;
				if (addr1.ChannelID != addr2.ChannelID || addr1.ChipID != addr2.ChipID || addr1.DieID != addr2.DieID || addr1.PlaneID != addr2.PlaneID || addr1.BlockID != addr2.BlockID || addr1.PageID != addr2.PageID) {
					ERRO("TSU_OutOfOrder: read transaction is merged with a different transaction!")
				}
				switch ((*it)->Source)
				{
				case Transaction_Source_Type::CACHE:
				case Transaction_Source_Type::USERIO:
				case Transaction_Source_Type::MAPPING:
				case Transaction_Source_Type::GC_WL:
				case Transaction_Source_Type::REPAIR:
					break;
				default:
					ERRO("TSU_OutOfOrder: unknown source type for a read transaction!")
				}

				read_access_merge_pool.at(page_ppa)->same_operation_transactions.push_back(*it);
				break;
			} else {
				read_access_merge_pool.insert(std::pair<PPA_type, NVM_Transaction_Flash *>(page_ppa, *it));
			}
			switch ((*it)->Source)
			{
			case Transaction_Source_Type::CACHE:
			case Transaction_Source_Type::USERIO:
				if (Device_Parameter_Set::SchedulerForRequestAlignment) {
					insert_read_for_alignment(&UserReadTRQueue[(*it)->Address.ChannelID][(*it)->Address.ChipID][(*it)->Address.DieID][(*it)->Address.PlaneID], (*it));
				} else {
					UserReadTRQueue[(*it)->Address.ChannelID][(*it)->Address.ChipID][(*it)->Address.DieID][(*it)->Address.PlaneID].push_back((*it));
				}
				break;
			case Transaction_Source_Type::MAPPING:
				MappingReadTRQueue[(*it)->Address.ChannelID][(*it)->Address.ChipID][(*it)->Address.DieID][(*it)->Address.PlaneID].push_back((*it));
				break;
			case Transaction_Source_Type::GC_WL:
				GCReadTRQueue[(*it)->Address.ChannelID][(*it)->Address.ChipID][(*it)->Address.DieID][(*it)->Address.PlaneID].push_back((*it));
				break;
			case Transaction_Source_Type::REPAIR:
				ERRO("TSU_OutOfOrder: REPAIR transaction should not be scheduled here!");
				break;
			default:
				PRINT_ERROR("TSU_OutOfOrder: unknown source type for a read transaction!")
			}
			break;
		case Transaction_Type::WRITE:
			{
			NVM_Transaction_Flash_WR *write_tr = static_cast<NVM_Transaction_Flash_WR *>(*it);
			bool is_write_buffered = false;
			auto &count = line_buffer[(*it)->Address.ChannelID][(*it)->Address.ChipID][(*it)->Address.DieID][(*it)->Address.BlockID].first;
			auto &pgid = line_buffer[(*it)->Address.ChannelID][(*it)->Address.ChipID][(*it)->Address.DieID][(*it)->Address.BlockID].second;
			// INFO(write_tr->Address.toString() << ", pgid: " << pgid << ", count: " << count);
			if (write_tr->ExecutionMode == WriteExecutionModeType::SIMPLE) {
				assert(write_tr->Address.PageID == pgid);
				count++;
				is_write_buffered = Device_Parameter_Set::FLASH_MPWB && count < plane_no_per_die * Device_Parameter_Set::SubpagesPerPage;
			} else if (write_tr->ExecutionMode == WriteExecutionModeType::COPYBACK) {
				pgid = (pgid + 1) % Device_Parameter_Set::Flash_Parameters.Page_No_Per_Block; // mrow copyback writes a line at a time.
			} else {
				// INFO("CPBK Write :" << write_tr->Address.toString() << ", Now LineID: " << pgid << ", Count: " << count);
				ERRO("TSU_OutOfOrder: Unknown write execution mode!");
			}
			if (is_write_buffered)
			{
				// INFO("MPWB Write :" << write_tr->Address.toString() << ", Now LineID: " << pgid << ", Count: " << count);
				(*it)->serv_src = SERVICE_SOURCE::FLASH_MPWB;
				// Note: MPWB makes the transaction statistics not accurate (e.g., wait time, execution time ...).
				// Schedule the transaction to be serviced from the write buffer. Let the transaction wait for 1us for now.
				// memory copy delay.
				Simulator->Register_sim_event(Simulator->Time() + 1000, this, *it, (int)TSU_EventType::SERVICED_FROM_PARAWRITE_BUFFER);
				_NVMController->Set_metadata((*it)->Address, {(*it)->LPA, 0});
				/* Maintain transaction queue statistics. */
				switch ((*it)->Source)
				{
				case Transaction_Source_Type::CACHE:
				case Transaction_Source_Type::USERIO:
				case Transaction_Source_Type::PARITY:
					UserWriteTRQueue[(*it)->Address.ChannelID][(*it)->Address.ChipID][(*it)->Address.DieID][(*it)->Address.PlaneID].UpdateTransactionStatisticForMPWB((*it));
					break;
				case Transaction_Source_Type::MAPPING:
					MappingWriteTRQueue[(*it)->Address.ChannelID][(*it)->Address.ChipID][(*it)->Address.DieID][(*it)->Address.PlaneID].UpdateTransactionStatisticForMPWB((*it));
					break;
				case Transaction_Source_Type::GC_WL:
					GCWriteTRQueue[(*it)->Address.ChannelID][(*it)->Address.ChipID][(*it)->Address.DieID][(*it)->Address.PlaneID].UpdateTransactionStatisticForMPWB((*it));
					break;
				default:
					PRINT_ERROR("TSU_OutOfOrder: unknown source type for a write transaction!")
				}
			} else {
				(*it)->serv_src = SERVICE_SOURCE::FLASH;
				if (write_tr->ExecutionMode == WriteExecutionModeType::SIMPLE) {
					// INFO("Flash Write :" << write_tr->Address.toString() << ", Now LineID: " << pgid << ", Count: " << count);
					count = 0;
					pgid = (pgid + 1) % Device_Parameter_Set::Flash_Parameters.Page_No_Per_Block;
				} else if (write_tr->ExecutionMode == WriteExecutionModeType::COPYBACK) {
				} else {
					ERRO("TSU_OutOfOrder: Unknown write execution mode!");
				}

				switch ((*it)->Source)
				{
				case Transaction_Source_Type::CACHE:
				case Transaction_Source_Type::USERIO:
				case Transaction_Source_Type::PARITY:
					UserWriteTRQueue[(*it)->Address.ChannelID][(*it)->Address.ChipID][(*it)->Address.DieID][(*it)->Address.PlaneID].push_back((*it));
					break;
				case Transaction_Source_Type::MAPPING:
					MappingWriteTRQueue[(*it)->Address.ChannelID][(*it)->Address.ChipID][(*it)->Address.DieID][(*it)->Address.PlaneID].push_back((*it));
					break;
				case Transaction_Source_Type::GC_WL:
					GCWriteTRQueue[(*it)->Address.ChannelID][(*it)->Address.ChipID][(*it)->Address.DieID][(*it)->Address.PlaneID].push_back((*it));
					break;
				default:
					PRINT_ERROR("TSU_OutOfOrder: unknown source type for a write transaction!")
				}
			}
			}
			break;
		case Transaction_Type::ERASE:
			GCEraseTRQueue[(*it)->Address.ChannelID][(*it)->Address.ChipID][(*it)->Address.DieID][(*it)->Address.PlaneID].push_back((*it));
			break;
		default:
			ERRO("Unknown transaction type.");
			break;
		}
	}

	for (flash_channel_ID_type channelID = 0; channelID < channel_count; channelID++)
	{
		if (_NVMController->Get_channel_status(channelID) == BusChannelStatus::IDLE)
		{
			for (unsigned int i = 0; i < chip_no_per_channel; i++)
			{
				NVM::FlashMemory::Flash_Chip *chip = _NVMController->Get_chip(channelID, Round_robin_turn_of_channel[channelID]);
				//The TSU does not check if the chip is idle or not since it is possible to suspend a busy chip and issue a new command
				process_chip_requests(chip);
				Round_robin_turn_of_channel[channelID] = (flash_chip_ID_type)(Round_robin_turn_of_channel[channelID] + 1) % chip_no_per_channel;
				if (_NVMController->Get_channel_status(chip->ChannelID) != BusChannelStatus::IDLE)
				{
					break;
				}
			}
		}
	}
}

void TSU_OutOfOrder::RAIN_Reconstruct_SIMP(NVM::FlashMemory::Flash_Chip *chip_in_rain)
{
	// Deprecated
}

void TSU_OutOfOrder::RAIN_Reconstruct_AIMP(NVM::FlashMemory::Flash_Chip *chip_in_rain)
{
	// Deprecated
}

bool TSU_OutOfOrder::service_read_transaction(NVM::FlashMemory::Flash_Chip *chip)
{
	Flash_Transaction_Queue **sourceQueue1 = NULL, **sourceQueue2 = NULL;

	//Flash transactions that are related to FTL mapping data have the highest priority
	if (mapping_read_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
	{
		sourceQueue1 = MappingReadTRQueue[chip->ChannelID][chip->ChipID];
		if (ftl->GC_and_WL_Unit->GC_is_in_urgent_mode(chip) && gc_read_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
		{
			sourceQueue2 = GCReadTRQueue[chip->ChannelID][chip->ChipID];
		}
		else if (user_read_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
		{
			sourceQueue2 = UserReadTRQueue[chip->ChannelID][chip->ChipID];
		}
	}
	else if (ftl->GC_and_WL_Unit->GC_is_in_urgent_mode(chip) && !ftl->GC_and_WL_Unit->Is_Token_Based_GC())
	{
		//If flash transactions related to GC are prioritzed (non-preemptive execution mode of GC), then GC queues are checked first
		// For token-based GC, writes are throttled. So no need to stop writes.

		// prioritize read since reading all pages into memory in GC consumes GiB level memory.
		// Read a page and immidiately write it is the memory-efficient way to perform GC.
		// This is also FEMU's way to do GC. So it should be typical for superblock-based FTL.
		// And Token-based GC also have a similar behavior (read & write immidiately).
		if (gc_write_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
		{
			return false;
		}
		/* STILL Prioritize read even in URGENT GC. */
		else if (gc_read_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
		{
			sourceQueue1 = GCReadTRQueue[chip->ChannelID][chip->ChipID];
			if (user_read_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
			{
				sourceQueue2 = UserReadTRQueue[chip->ChannelID][chip->ChipID];
			}
		}
		else if (gc_erase_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
		{
			return false;
		}
		else if (user_read_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
		{
			sourceQueue1 = UserReadTRQueue[chip->ChannelID][chip->ChipID];
		}
		// DONT Prioritize read even in URGENT GC.
		// else if (UserReadTRQueue[chip->ChannelID][chip->ChipID].size() > 0)
		// {
		// 	sourceQueue1 = &UserReadTRQueue[chip->ChannelID][chip->ChipID];
		// }
		else
		{
			return false;
		}
	}
	else
	{
		//If GC is currently executed in the preemptive mode, then user IO transaction queues are checked first
		if (user_read_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
		{
			sourceQueue1 = UserReadTRQueue[chip->ChannelID][chip->ChipID];
			if (repair_read_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
			{
				sourceQueue2 = RepairReadTRQueue[chip->ChannelID][chip->ChipID];
			}
			else if (gc_read_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
			{
				sourceQueue2 = GCReadTRQueue[chip->ChannelID][chip->ChipID];
			}
		}
		else if (repair_read_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
		{
			sourceQueue1 = RepairReadTRQueue[chip->ChannelID][chip->ChipID];
			if (gc_read_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
			{
				sourceQueue2 = GCReadTRQueue[chip->ChannelID][chip->ChipID];
			}
		}
		else if (user_write_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
		{
			return false;
		}
		else if (gc_read_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
		{
			sourceQueue1 = GCReadTRQueue[chip->ChannelID][chip->ChipID];
		}
		else
		{
			return false;
		}
	}

	bool suspensionRequired = false;
	ChipStatus cs = _NVMController->GetChipStatus(chip);
	switch (cs)
	{
	case ChipStatus::IDLE:
		break;
	case ChipStatus::WRITING:
		if (!programSuspensionEnabled || _NVMController->HasSuspendedCommand(chip))
		{
			return false;
		}
		if (_NVMController->Expected_finish_time(chip) - Simulator->Time() < writeReasonableSuspensionTimeForRead)
		{
			return false;
		}
		suspensionRequired = true;
		break;
	case ChipStatus::ERASING:
		if (!eraseSuspensionEnabled || _NVMController->HasSuspendedCommand(chip))
		{
			return false;
		}
		if (_NVMController->Expected_finish_time(chip) - Simulator->Time() < eraseReasonableSuspensionTimeForRead)
		{
			return false;
		}
		suspensionRequired = true;
		break;
	case ChipStatus::READING:
	case ChipStatus::WAIT_FOR_DATA_OUT:
		if (Device_Parameter_Set::use_cache_ondie) {
			if (chip->PB_TXNS && chip->CB_TXNS) return false;
			assert(asyncIMP == false); // cache read is not supported for aimp for simple.
		} else {
			return false;
		}
		break;
	default:
		// When chip is in busy reading, asynchrounous independent read is still can be issued.
		if (asyncIMP == false) {
			return false;
		}
		break;
	}

	if (asyncIMP == false) {
		issue_command_to_chip(sourceQueue1[0] /* because die_no_per_chip = 1 */, sourceQueue2 ? sourceQueue2[0] : nullptr /* because die_no_per_chip = 1 */, Transaction_Type::READ, suspensionRequired);
	} else {
		std::vector<Flash_Transaction_Queue **> iterq = { UserReadTRQueue[chip->ChannelID][chip->ChipID], RepairReadTRQueue[chip->ChannelID][chip->ChipID], GCReadTRQueue[chip->ChannelID][chip->ChipID] };
		for (int qid = 0; qid < iterq.size(); qid++) {
			sourceQueue1 = iterq[qid];
			auto txnq = sourceQueue1[0];
			int qsz = 0;
			for (int plane_id = 0; plane_id < plane_no_per_die; plane_id++) qsz += txnq[plane_id].size();
			if (qsz > 0) {
				issue_command_to_chip(sourceQueue1[0] /* because die_no_per_chip = 1 */, nullptr /* because die_no_per_chip = 1 */, Transaction_Type::READ, suspensionRequired);
			}
		}
	}

	return true;
}

bool TSU_OutOfOrder::service_write_transaction(NVM::FlashMemory::Flash_Chip *chip)
{
	Flash_Transaction_Queue **sourceQueue1 = NULL, **sourceQueue2 = NULL;

	//If flash transactions related to GC are prioritzed (non-preemptive execution mode of GC), then GC queues are checked first
	if (ftl->GC_and_WL_Unit->GC_is_in_urgent_mode(chip) && !ftl->GC_and_WL_Unit->Is_Token_Based_GC())
	{
		if (gc_write_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
		{
			sourceQueue1 = GCWriteTRQueue[chip->ChannelID][chip->ChipID];
			if (user_write_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
			{
				sourceQueue2 = UserWriteTRQueue[chip->ChannelID][chip->ChipID];
			}
		}
		else if (gc_erase_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
		{
			return false;
		}
		else if (user_write_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
		{
			sourceQueue1 = UserWriteTRQueue[chip->ChannelID][chip->ChipID];
		}
		else
		{
			return false;
		}
	}
	else
	{
		//If GC is currently executed in the preemptive mode, then user IO transaction queues are checked first
		if (user_write_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
		{
			sourceQueue1 = UserWriteTRQueue[chip->ChannelID][chip->ChipID];
			if (gc_write_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
			{
				sourceQueue2 = GCWriteTRQueue[chip->ChannelID][chip->ChipID];
			}
		}
		else if (gc_write_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0)
		{
			sourceQueue1 = GCWriteTRQueue[chip->ChannelID][chip->ChipID];
		}
		else
		{
			return false;
		}
	}

	bool suspensionRequired = false;
	ChipStatus cs = _NVMController->GetChipStatus(chip);
	switch (cs)
	{
	case ChipStatus::IDLE:
		break;
	case ChipStatus::ERASING:
		if (!eraseSuspensionEnabled || _NVMController->HasSuspendedCommand(chip))
			return false;
		if (_NVMController->Expected_finish_time(chip) - Simulator->Time() < eraseReasonableSuspensionTimeForWrite)
			return false;
		suspensionRequired = true;
	case ChipStatus::WRITING:
		if (Device_Parameter_Set::use_cache_ondie) {
			assert(chip->PB_TXNS > 0);
			if (chip->CB_TXNS > 0) return false;
			// if (user_read_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0) return false;
			for (int i = 0; i < plane_no_per_die; i++) {
				// if (sourceQueue1[0][i].begin() == sourceQueue1[0][i].end()) continue;
				auto txn = sourceQueue1[0][i].front().transaction_;
				if (txn->Type == Transaction_Type::WRITE && static_cast<NVM_Transaction_Flash_WR*>(txn)->ExecutionMode == WriteExecutionModeType::SIMPLE) {
					// this is legal.
				} else {
					// copyback is not allowed for cache command.
					return false;
				}
			}
		} else {
			return false;
		}
		break;
	default:
		return false;
	}

	issue_command_to_chip(sourceQueue1[0] /* because die_no_per_chip = 1 */, sourceQueue2 ? sourceQueue2[0] : nullptr /* because die_no_per_chip = 1 */, Transaction_Type::WRITE, suspensionRequired);

	return true;
}

bool TSU_OutOfOrder::service_erase_transaction(NVM::FlashMemory::Flash_Chip *chip)
{
	bool has_other_transactions = gc_read_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0;
	has_other_transactions |= user_read_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0;
	has_other_transactions |= gc_write_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0;
	has_other_transactions |= user_write_get_chip_queue_size(chip->ChannelID, chip->ChipID) > 0;
	if (_NVMController->GetChipStatus(chip) != ChipStatus::IDLE)
	{
		return false;
	}

	Flash_Transaction_Queue **source_queue = GCEraseTRQueue[chip->ChannelID][chip->ChipID];
	if (gc_erase_get_chip_queue_size(chip->ChannelID, chip->ChipID) == 0)
	{
		if (has_other_transactions)
			PRINT_ERROR("NO ERASE TRANSACTIONS TO SERVICE!")
		return false;
	}

	issue_command_to_chip(source_queue[0] /* because die_no_per_chip = 1 */, NULL, Transaction_Type::ERASE, false);

	return true;
}

Flash_Transaction_Queue *TSU_OutOfOrder::GetRarityReadTransactionQueue(flash_channel_ID_type channel_id, flash_chip_ID_type chip_id, flash_die_ID_type die_id)
{
	return RepairReadTRQueue[channel_id][chip_id][die_id];
}

void TSU_OutOfOrder::PrintRAINGroupQueueStats(int channelID) {
	int rainGroupID = ftl->PlaneID_To_RAIN_GroupID[channelID][0][0][0];
	std::cout << rainGroupID << "\t(";
	for (auto &plane_identifier : ftl->RAIN_Group_Instances[rainGroupID].plane_vector) {
		std::cout << UserReadTRQueue[plane_identifier.channel_id][plane_identifier.chip_id][plane_identifier.die_id][plane_identifier.plane_id].size() << ",";
	}
	std::cout << ")" << std::endl;
}

void TSU_OutOfOrder::RemoveTransactionFromQueue(NVM_Transaction_Flash *transaction) {
	switch (transaction->Type)
	{
	case Transaction_Type::READ:
		if (transaction->Source == Transaction_Source_Type::CACHE ||
			transaction->Source == Transaction_Source_Type::USERIO) {
			// INFO("Remove UserReadTRQueue " << transaction->Address.ChannelID << " " << transaction->Address.ChipID << " " << transaction->Address.DieID << " " << transaction->Address.PlaneID << " " << transaction->LPA << " " << UserReadTRQueue[transaction->Address.ChannelID][transaction->Address.ChipID][transaction->Address.DieID][transaction->Address.PlaneID].size());
			UserReadTRQueue[transaction->Address.ChannelID][transaction->Address.ChipID][transaction->Address.DieID][transaction->Address.PlaneID].remove(transaction);
		} else if (transaction->Source == Transaction_Source_Type::REPAIR) {
			RepairReadTRQueue[transaction->Address.ChannelID][transaction->Address.ChipID][transaction->Address.DieID][transaction->Address.PlaneID].remove(transaction);
			// INFO("Remove RepairReadTRQueue " << transaction->Address.ChannelID << " " << transaction->Address.ChipID << " " << transaction->Address.DieID << " " << transaction->Address.PlaneID);
		} else if (transaction->Source == Transaction_Source_Type::MAPPING) {
			MappingReadTRQueue[transaction->Address.ChannelID][transaction->Address.ChipID][transaction->Address.DieID][transaction->Address.PlaneID].remove(transaction);
		} else if (transaction->Source == Transaction_Source_Type::GC_WL) {
			GCReadTRQueue[transaction->Address.ChannelID][transaction->Address.ChipID][transaction->Address.DieID][transaction->Address.PlaneID].remove(transaction);
		} else {
			ERRO("TSU_OutOfOrder: unknown source type for a read transaction!")
		}
		break;
	case Transaction_Type::WRITE:
		if (transaction->Source == Transaction_Source_Type::CACHE ||
			transaction->Source == Transaction_Source_Type::USERIO) {
			UserWriteTRQueue[transaction->Address.ChannelID][transaction->Address.ChipID][transaction->Address.DieID][transaction->Address.PlaneID].remove(transaction);
		} else if (transaction->Source == Transaction_Source_Type::MAPPING) {
			MappingWriteTRQueue[transaction->Address.ChannelID][transaction->Address.ChipID][transaction->Address.DieID][transaction->Address.PlaneID].remove(transaction);
		} else if (transaction->Source == Transaction_Source_Type::GC_WL) {
			GCWriteTRQueue[transaction->Address.ChannelID][transaction->Address.ChipID][transaction->Address.DieID][transaction->Address.PlaneID].remove(transaction);
		} else {
			ERRO("TSU_OutOfOrder: unknown source type for a write transaction!")
		}
		break;
	case Transaction_Type::ERASE:
		if (transaction->Source == Transaction_Source_Type::GC_WL) {
			GCEraseTRQueue[transaction->Address.ChannelID][transaction->Address.ChipID][transaction->Address.DieID][transaction->Address.PlaneID].remove(transaction);
		} else {
			ERRO("TSU_OutOfOrder: unknown source type for a erase transaction!")
		}
		break;
	default:
		ERRO("TSU_OutOfOrder: unknown transaction type!")
		break;
	}
}
} // namespace SSD_Components
