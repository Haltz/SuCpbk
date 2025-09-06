#include "../../sim/Sim_Defs.h"
#include "../../sim/Engine.h"
#include "Flash_Chip.h"
#include "Device_Parameter_Set.h"


namespace NVM
{
	namespace FlashMemory
	{
		Flash_Chip::Flash_Chip(const sim_object_id_type& id, flash_channel_ID_type channelID, flash_chip_ID_type localChipID,
			Flash_Technology_Type flash_technology, 
			unsigned int dieNo, unsigned int PlaneNoPerDie, unsigned int Block_no_per_plane, unsigned int Page_no_per_block,
			sim_time_type* readLatency, sim_time_type* programLatency, sim_time_type eraseLatency,
			sim_time_type suspendProgramLatency, sim_time_type suspendEraseLatency,
			sim_time_type commProtocolDelayRead, sim_time_type commProtocolDelayWrite, sim_time_type commProtocolDelayErase)
			: NVM_Chip(id), ChannelID(channelID), ChipID(localChipID), flash_technology(flash_technology),
			status(Internal_Status::IDLE), die_no(dieNo), plane_no_in_die(PlaneNoPerDie), block_no_in_plane(Block_no_per_plane), page_no_per_block(Page_no_per_block),
			_RBSignalDelayRead(commProtocolDelayRead), _RBSignalDelayWrite(commProtocolDelayWrite), _RBSignalDelayErase(commProtocolDelayErase),
			lastTransferStart(INVALID_TIME), executionStartTime(INVALID_TIME), expectedFinishTime(INVALID_TIME),
			STAT_readCount(0), STAT_progamCount(0), STAT_eraseCount(0),
			STAT_totalSuspensionCount(0), STAT_totalResumeCount(0),
			STAT_totalExecTime(0), STAT_totalXferTime(0), STAT_totalOverlappedXferExecTime(0)
		{
			int bits_per_cell = static_cast<int>(flash_technology);
			_readLatency = new sim_time_type[bits_per_cell];
			_programLatency = new sim_time_type[bits_per_cell];
			for (int i = 0; i < bits_per_cell; i++) {
				_readLatency[i] = readLatency[i];
				_programLatency[i] = programLatency[i];
			}
			_eraseLatency = eraseLatency;
			_suspendProgramLatency = suspendProgramLatency;
			_suspendEraseLatency = suspendEraseLatency;
			idleDieNo = dieNo;
			Dies = new Die*[dieNo];
			for (unsigned int dieID = 0; dieID < dieNo; dieID++) {
				Dies[dieID] = new Die(PlaneNoPerDie, Block_no_per_plane, Page_no_per_block);
			}
		}

		Flash_Chip::~Flash_Chip()
		{
			for (unsigned int dieID = 0; dieID < die_no; dieID++) {
				delete Dies[dieID];
			}
			delete[] Dies;
			delete[] _readLatency;
			delete[] _programLatency;
		}

		void Flash_Chip::Connect_to_chip_ready_signal(ChipReadySignalHandlerType function)
		{
			connectedReadyHandlers.push_back(function);
		}
		
		void Flash_Chip::Start_simulation()
		{
		}

		void Flash_Chip::Validate_simulation_config()
		{
			if (Dies == NULL || die_no == 0) {
				PRINT_ERROR("Flash chip " << ID() << ": has no dies!")
			}

			for (unsigned int i = 0; i < die_no; i++) {
				if (Dies[i]->Planes == NULL) {
					PRINT_ERROR("Flash chip" << ID() << ": die (" + ID() + ") has no planes!")
				}
			}
		}
		
		void Flash_Chip::Change_memory_status_preconditioning(const NVM_Memory_Address* address, const void* status_info)
		{
			Physical_Page_Address* flash_address = (Physical_Page_Address*)address;
			Dies[flash_address->DieID]->Planes[flash_address->PlaneID]->Blocks[flash_address->BlockID]->Pages[flash_address->PageID].Metadata[flash_address->SubpageID].LPA = *(LPA_type*)status_info;
		}
		
		void Flash_Chip::Setup_triggers()
		{
			MQSimEngine::Sim_Object::Setup_triggers();
		}
		
		void Flash_Chip::Execute_simulator_event(MQSimEngine::Sim_Event* ev)
		{
			Chip_Sim_Event_Type eventType = (Chip_Sim_Event_Type)ev->Type;
			Flash_Command* command = (Flash_Command*)ev->Parameters;

			switch (eventType) {
				case Chip_Sim_Event_Type::COMMAND_FINISHED:
					finish_command_execution(command);
					break;
				case Chip_Sim_Event_Type::COMMAND_FINISHED_AIMP:
					finish_command_execution_AIMP(command);
					break;
				default:
					ERRO("Unhandled event type in Flash_Chip!")
					break;
			}
		}

		NVM::FlashMemory::PageMetadata Flash_Chip::Get_metadata(NVM::FlashMemory::Physical_Page_Address addr)//A simplification to decrease the complexity of GC execution! The GC unit may need to know the metadata of a page to decide if a page is valid or invalid. 
		{
			Page* page = &(Dies[addr.DieID]->Planes[addr.PlaneID]->Blocks[addr.BlockID]->Pages[addr.PageID]);
			return page->Metadata[addr.SubpageID];
		}

		void Flash_Chip::Set_metadata(NVM::FlashMemory::Physical_Page_Address addr, NVM::FlashMemory::PageMetadata meta)//A simplification to decrease the complexity of GC execution! The GC unit may need to know the metadata of a page to decide if a page is valid or invalid. 
		{
			Dies[addr.DieID]->Planes[addr.PlaneID]->Blocks[addr.BlockID]->Pages[addr.PageID].Write_metadata(meta, addr.SubpageID);
		}

		void Flash_Chip::start_command_execution(Flash_Command* command)
		{
			Die* targetDie = Dies[command->Address[0].DieID];

			//If this is a simple command (not multiplane) then there should be only one address
			assert ((command->Address.size() > 1 && (command->CommandCode == CMD_READ_PAGE || command->CommandCode == CMD_PROGRAM_PAGE || command->CommandCode == CMD_ERASE_BLOCK) && Device_Parameter_Set::SubpagesPerPage == 1) == false);

			targetDie->Expected_finish_time = Simulator->Time() + Get_command_execution_latency(command->CommandCode, command->Address[0].PageID);
			if (Device_Parameter_Set::QuickTransfer && command->CommandCode == CMD_READ_PAGE_MULTIPLANE && command->AggressiveTASAP) {
				command->nrSubCommands = command->Address.size();
				for (int idx = 0; idx < command->Address.size(); idx++) {
					Flash_Command *subcommand = new Flash_Command(*command);
					subcommand->SubCommandAddress = command->Address[idx];
					subcommand->isSubCommand = true;
					subcommand->parentCommand = command;

					targetDie->CommandFinishEvent = Simulator->Register_sim_event(
						Simulator->Time() + Get_command_execution_latency(command->CommandCode, command->Address[idx].PageID),
						this, subcommand, static_cast<int>(Chip_Sim_Event_Type::COMMAND_FINISHED));
				}
			} else {
				targetDie->CommandFinishEvent = Simulator->Register_sim_event(targetDie->Expected_finish_time,
					this, command, static_cast<int>(Chip_Sim_Event_Type::COMMAND_FINISHED));
			}
			targetDie->CurrentCMD = command;
			targetDie->Status = DieStatus::BUSY;
			idleDieNo--;

			if (status == Internal_Status::IDLE) {
				executionStartTime = Simulator->Time();
				expectedFinishTime = targetDie->Expected_finish_time;
				status = Internal_Status::BUSY;
			}

			DEBUG("Command execution started on channel: " << this->ChannelID << " chip: " << this->ChipID)
		}

		void Flash_Chip::start_command_execution_AIMP(Flash_Command* command)
		{
			Die* targetDie = Dies[command->Address[0].DieID];
			Plane* targetPlane = Dies[command->Address[0].DieID]->Planes[command->Address[0].PlaneID];

			//If this is a simple command (not multiplane) then there should be only one address
			// a AIMP command may have multiple subpage transactions.
			// if (command->Address.size() > 1 || command->CommandCode != CMD_READ_PAGE) {
			// 	ERRO("Flash chip " << ID() << ": executing a flash operation on a busy die!");
			// }

			sim_time_type expected_finish_time = Simulator->Time() + Get_command_execution_latency(command->CommandCode, command->Address[0].PageID);
			if (targetDie->Expected_finish_time < expected_finish_time) {
				targetDie->Expected_finish_time = expected_finish_time; // expected finish time of the last finished AIMP read command.
			}

			// Quick transfer is of no use for AIMP.
			targetDie->CommandFinishEvent = Simulator->Register_sim_event(expected_finish_time,
				this, command, static_cast<int>(Chip_Sim_Event_Type::COMMAND_FINISHED_AIMP));

			// If die transition from idle to busy, decrement the idle die counter.
			if (targetDie->Status != DieStatus::BUSY) idleDieNo--;

			targetDie->CurrentCMD = command;
			targetDie->Status = DieStatus::BUSY;

			// The target plane must be idle.
			if (targetPlane->Status_AIMP == PlaneStatus::BUSY) {
				ERRO("Flash chip " << this->ChipID << ": executing a flash operation on a busy plane!");
			}

			targetPlane->CurrentCMD_AIMP = command;
			targetPlane->Status_AIMP = PlaneStatus::BUSY;

			if (status == Internal_Status::IDLE) {
				executionStartTime = Simulator->Time();
				expectedFinishTime = targetDie->Expected_finish_time;
				status = Internal_Status::BUSY;
			}

			DEBUG("Command execution started on channel: " << this->ChannelID << " chip: " << this->ChipID)
		}

		void Flash_Chip::finish_command_execution(Flash_Command* command)
		{
			Die* targetDie = Dies[command->Address[0].DieID];
			bool dieActiveCommandEnd = true;

			if (command->isSubCommand) {
				command->parentCommand->nrSubCommands--;
			}

			dieActiveCommandEnd = (command->isSubCommand == false) || (command->isSubCommand == true && command->parentCommand->nrSubCommands == 0);

			if (dieActiveCommandEnd) {
				targetDie->STAT_TotalReadTime += Get_command_execution_latency(command->CommandCode, command->Address[0].PageID);
				targetDie->Expected_finish_time = INVALID_TIME;
				targetDie->CommandFinishEvent = NULL;
				targetDie->CurrentCMD = NULL;
				targetDie->Status = DieStatus::IDLE;
				this->idleDieNo++;
				if (idleDieNo == die_no) {
					this->status = Internal_Status::IDLE;
					STAT_totalExecTime += Simulator->Time() - executionStartTime;
					if (this->lastTransferStart != INVALID_TIME) {
						STAT_totalOverlappedXferExecTime += Simulator->Time() - lastTransferStart;
					}
				}
			}
			switch (command->CommandCode)
			{
				case CMD_READ_PAGE:
				case CMD_READ_PAGE_MULTIPLANE:
				case CMD_READ_PAGE_COPYBACK:
				case CMD_READ_PAGE_COPYBACK_MULTIPLANE:
					DEBUG("Channel " << this->ChannelID << " Chip " << this->ChipID << "- Finished executing read command")
					if (command->isSubCommand) {
						STAT_readCount++;
						unsigned int planeCntr = 0;
						for (; planeCntr < command->Address.size(); planeCntr++) {
							if (command->SubCommandAddress.PlaneID == command->Address[planeCntr].PlaneID) {
								break;
							}
						}
						targetDie->Planes[command->SubCommandAddress.PlaneID]->Read_count++;
						targetDie->Planes[command->SubCommandAddress.PlaneID]->Blocks[command->SubCommandAddress.BlockID]->Pages[command->SubCommandAddress.PageID].Read_metadata(command->Meta_data[planeCntr], command->SubCommandAddress.SubpageID);
					} else {
						for (unsigned int planeCntr = 0; planeCntr < command->Address.size(); planeCntr++) {
							STAT_readCount++;
							targetDie->Planes[command->Address[planeCntr].PlaneID]->Read_count++;
							targetDie->Planes[command->Address[planeCntr].PlaneID]->Blocks[command->Address[planeCntr].BlockID]->Pages[command->Address[planeCntr].PageID].Read_metadata(command->Meta_data[planeCntr], command->Address[planeCntr].SubpageID);
						}
					}
					break;
				case CMD_PROGRAM_PAGE:
				case CMD_PROGRAM_PAGE_MULTIPLANE:
				case CMD_PROGRAM_PAGE_COPYBACK:
				case CMD_PROGRAM_PAGE_COPYBACK_MULTIPLANE:
					DEBUG("Channel " << this->ChannelID << " Chip " << this->ChipID << "- Finished executing program command")
					for (unsigned int planeCntr = 0; planeCntr < command->Address.size(); planeCntr++) {
						STAT_progamCount++;
						targetDie->Planes[command->Address[planeCntr].PlaneID]->Progam_count++;
						targetDie->Planes[command->Address[planeCntr].PlaneID]->Blocks[command->Address[planeCntr].BlockID]->Pages[command->Address[planeCntr].PageID].Write_metadata(command->Meta_data[planeCntr], command->Address[planeCntr].SubpageID);
						if (command->Meta_data[planeCntr].LPA == PARITY_LPA) {
							// INFO("Parity page programmed in flash chip " << ID() << " at die " << command->Address[planeCntr].DieID << ", plane " << command->Address[planeCntr].PlaneID << ", block " << command->Address[planeCntr].BlockID << ", page " << command->Address[planeCntr].PageID << " " << (int)(targetDie->Planes[command->Address[planeCntr].PlaneID]->Blocks[command->Address[planeCntr].BlockID]->Pages[command->Address[planeCntr].PageID].Metadata.LPA == PARITY_LPA));
						} else if (command->Meta_data[planeCntr].LPA == NO_LPA) {
							ERRO("Program page with reverse LPA = NO_LPA.");
						}
					}
					break;
				case CMD_ERASE_BLOCK:
				case CMD_ERASE_BLOCK_MULTIPLANE:
				{
					for (unsigned int planeCntr = 0; planeCntr < command->Address.size(); planeCntr++) {
						STAT_eraseCount++;
						targetDie->Planes[command->Address[planeCntr].PlaneID]->Erase_count++;
						Block* targetBlock = targetDie->Planes[command->Address[planeCntr].PlaneID]->Blocks[command->Address[planeCntr].BlockID];
						for (unsigned int i = 0; i < page_no_per_block; i++) {
							//targetBlock->Pages[i].Metadata.SourceStreamID = NO_STREAM;
							//targetBlock->Pages[i].Metadata.Status = FREE_PAGE;
							for (unsigned int j = 0; j < MAX_SUBPAGE; j++) {
								targetBlock->Pages[i].Metadata[j].LPA = NO_LPA;
							}
						}
					}
					break;
				}
				default:
					PRINT_ERROR("Flash chip " << ID() << ": unhandled flash command type!")
			}

			//In MQSim, flash chips always announce their status using the ready/busy signal; the controller does not issue a die status read command
			broadcast_ready_signal(command);
		}

		void Flash_Chip::finish_command_execution_AIMP(Flash_Command* command)
		{
			Die* targetDie = Dies[command->Address[0].DieID];
			Plane* targetPlane = targetDie->Planes[command->Address[0].PlaneID];

			// FIXME: BUG Report HERE.
			if (command->isSubCommand) {
				ERRO("Quick Transfer is of no use for AIMP.");
			}

			targetPlane->Status_AIMP = PlaneStatus::IDLE;
			targetPlane->CurrentCMD_AIMP = nullptr;

			targetDie->STAT_TotalReadTime += Get_command_execution_latency(command->CommandCode, command->Address[0].PageID);
			if (AIMP_ReadCommands_OnDie_End(command->Address[0].DieID)) {
				targetDie->Expected_finish_time = INVALID_TIME;
				targetDie->CommandFinishEvent = NULL;
				targetDie->CurrentCMD = NULL;
				targetDie->Status = DieStatus::IDLE;
				this->idleDieNo++;
				if (idleDieNo == die_no) {
					this->status = Internal_Status::IDLE;
					STAT_totalExecTime += Simulator->Time() - executionStartTime;
					if (this->lastTransferStart != INVALID_TIME) {
						STAT_totalOverlappedXferExecTime += Simulator->Time() - lastTransferStart;
					}
				}
			}
			switch (command->CommandCode)
			{
				case CMD_READ_PAGE:
				case CMD_READ_PAGE_MULTIPLANE:
				case CMD_READ_PAGE_COPYBACK:
				case CMD_READ_PAGE_COPYBACK_MULTIPLANE:
					DEBUG("Channel " << this->ChannelID << " Chip " << this->ChipID << "- Finished executing read command")
					for (unsigned int planeCntr = 0; planeCntr < command->Address.size(); planeCntr++) {
						STAT_readCount++;
						targetDie->Planes[command->Address[planeCntr].PlaneID]->Read_count++;
						targetDie->Planes[command->Address[planeCntr].PlaneID]->Blocks[command->Address[planeCntr].BlockID]->Pages[command->Address[planeCntr].PageID].Read_metadata(command->Meta_data[planeCntr], command->Address[planeCntr].SubpageID);
					}
					break;
				case CMD_PROGRAM_PAGE:
				case CMD_PROGRAM_PAGE_MULTIPLANE:
				case CMD_PROGRAM_PAGE_COPYBACK:
				case CMD_PROGRAM_PAGE_COPYBACK_MULTIPLANE:
					ERRO("CMD_PROGRAM not supported in AIMP.");
					break;
				case CMD_ERASE_BLOCK:
				case CMD_ERASE_BLOCK_MULTIPLANE:
					ERRO("CMD_ERASE not supported in AIMP.");
					break;
				default:
					PRINT_ERROR("Flash chip " << ID() << ": unhandled flash command type!")
			}

			//In MQSim, flash chips always announce their status using the ready/busy signal; the controller does not issue a die status read command
			broadcast_ready_signal(command);
		}

		void Flash_Chip::broadcast_ready_signal(Flash_Command* command)
		{
			for (std::vector<ChipReadySignalHandlerType>::iterator it = connectedReadyHandlers.begin();
				it != connectedReadyHandlers.end(); it++) {
				(*it)(this, command);
			}
		}

		void Flash_Chip::Suspend(flash_die_ID_type dieID)
		{
			STAT_totalExecTime += Simulator->Time() - executionStartTime;

			Die* targetDie = Dies[dieID];
			if (targetDie->Suspended) {
				PRINT_ERROR("Flash chip" << ID() << ": suspending a previously suspended flash chip! This is illegal.")
			}

			/*if (targetDie->CurrentCMD & CMD_READ != 0)
			throw "Suspend is not supported for read operations!";*/

			targetDie->RemainingSuspendedExecTime = targetDie->Expected_finish_time - Simulator->Time();
			Simulator->Ignore_sim_event(targetDie->CommandFinishEvent);//The simulator engine should not execute the finish event for the suspended command
			targetDie->CommandFinishEvent = NULL;

			targetDie->SuspendedCMD = targetDie->CurrentCMD;
			targetDie->CurrentCMD = NULL;
			targetDie->Suspended = true;
			STAT_totalSuspensionCount++;

			targetDie->Status = DieStatus::IDLE;
			this->idleDieNo++;
			if (this->idleDieNo == die_no) {
				this->status = Internal_Status::IDLE;
			}

			executionStartTime = INVALID_TIME;
			expectedFinishTime = INVALID_TIME;
		}

		void Flash_Chip::Resume(flash_die_ID_type dieID)
		{
			Die* targetDie = Dies[dieID];
			if (!targetDie->Suspended) {
				PRINT_ERROR("Flash chip " << ID() << ": resume flash command is requested, but there is no suspended flash command!")
			}

			targetDie->CurrentCMD = targetDie->SuspendedCMD;
			targetDie->SuspendedCMD = NULL;
			targetDie->Suspended = false;
			STAT_totalResumeCount++;

			targetDie->Expected_finish_time = Simulator->Time() + targetDie->RemainingSuspendedExecTime;
			targetDie->CommandFinishEvent = Simulator->Register_sim_event(targetDie->Expected_finish_time,
				this, targetDie->CurrentCMD, static_cast<int>(Chip_Sim_Event_Type::COMMAND_FINISHED));
			if (targetDie->Expected_finish_time > this->expectedFinishTime) {
				this->expectedFinishTime = targetDie->Expected_finish_time;
			}

			targetDie->Status = DieStatus::BUSY;
			this->idleDieNo--;
			this->status = Internal_Status::BUSY;
			executionStartTime = Simulator->Time();
		}

		sim_time_type Flash_Chip::GetSuspendProgramTime()
		{
			return _suspendProgramLatency;
		}
	
		sim_time_type Flash_Chip::GetSuspendEraseTime()
		{
			return _suspendEraseLatency;
		}

		int Flash_Chip::GetPageType(flash_page_ID_type pageID) {
			Flash_Technology_Type ftt = Device_Parameter_Set::Flash_Parameters.Flash_Technology;
			if (ftt == Flash_Technology_Type::MLC) {
				return pageID % 2;
			} else if (ftt == Flash_Technology_Type::TLC) {
				//From: Yaakobi et al., "Characterization and Error-Correcting Codes for TLC Flash Memories", ICNC 2012
				return (pageID <= 5) ? 0 : ((pageID <= 7) ? 1 : (((pageID - 8) >> 1) % 3));
			} else if (ftt == Flash_Technology_Type::QLC) {
				return pageID % 4;
			}
			ERRO("UNKNOWN FLASH TYPE.");
		}

		void Flash_Chip::Report_results_in_XML(std::string name_prefix, Utils::XmlWriter& xmlwriter)
		{
			std::string tmp = name_prefix;
			xmlwriter.Write_start_element_tag(tmp + ".FlashChips");

			std::string attr = "ID";
			std::string val = "@" + std::to_string(ChannelID) + "@" + std::to_string(ChipID);
			xmlwriter.Write_attribute_string_inline(attr, val);

			attr = "Fraction_of_Time_in_Execution";
			val = std::to_string(STAT_totalExecTime / double(Simulator->Time()));
			xmlwriter.Write_attribute_string_inline(attr, val);

			attr = "Fraction_of_Time_in_DataXfer";
			val = std::to_string(STAT_totalXferTime / double(Simulator->Time()));
			xmlwriter.Write_attribute_string_inline(attr, val);

			attr = "Fraction_of_Time_in_DataXfer_and_Execution";
			val = std::to_string(STAT_totalOverlappedXferExecTime / double(Simulator->Time()));
			xmlwriter.Write_attribute_string_inline(attr, val);

			attr = "Fraction_of_Time_Idle";
			val = std::to_string((Simulator->Time() - STAT_totalOverlappedXferExecTime - STAT_totalXferTime) / double(Simulator->Time()));
			xmlwriter.Write_attribute_string_inline(attr, val);
		
			xmlwriter.Write_end_element_tag();
		}
	}
}
