#ifndef TSU_OUTOFORDER_H
#define TSU_OUTOFORDER_H

#include <list>
#include "TSU_Base.h"
#include "NVM_Transaction_Flash.h"
#include "NVM_PHY_ONFI_NVDDR2.h"
#include "FTL.h"
#include "Device_Parameter_Set.h"

namespace SSD_Components
{
class FTL;

/*
	* This class implements a transaction scheduling unit which supports:
	* 1. Out-of-order execution of flash transactions, similar to the Sprinkler proposal
	*    described in "Jung et al., Sprinkler: Maximizing resource utilization in many-chip
	*    solid state disks, HPCA, 2014".
	* 2. Program and erase suspension, similar to the proposal described in "G. Wu and X. He,
	*    Reducing SSD read latency via NAND flash program and erase suspension, FAST 2012".
	*/
class TSU_OutOfOrder : public TSU_Base
{
public:
	TSU_OutOfOrder(const sim_object_id_type &id, FTL *ftl,
				   NVM_PHY_ONFI_NVDDR2 *NVMController,
				   unsigned int Channel_no,
				   unsigned int chip_no_per_channel,
				   unsigned int DieNoPerChip,
				   unsigned int PlaneNoPerDie,
				   sim_time_type WriteReasonableSuspensionTimeForRead,
				   sim_time_type EraseReasonableSuspensionTimeForRead,
				   sim_time_type EraseReasonableSuspensionTimeForWrite,
				   bool EraseSuspensionEnabled,
				   bool ProgramSuspensionEnabled,
				   bool IRA_Command_Combination,
				   bool QuickTransfer);
	~TSU_OutOfOrder();

	void Schedule();

	void Start_simulation();
	void Validate_simulation_config();
	void Execute_simulator_event(MQSimEngine::Sim_Event *);
	void Report_results_in_XML(std::string name_prefix, Utils::XmlWriter &xmlwriter);

	void replace_min_ts(SSD_Components::Flash_Transaction_Queue &trq, sim_time_type &min_ts, Transaction_List_Type &rtype, Transaction_List_Type trq_type)
	{
		if (trq.size() > 0 && (trq.front().transaction_)->Issue_time < min_ts)
		{
			min_ts = (trq.front().transaction_)->Issue_time;
			rtype = trq_type;
		}
	}

	Flash_Transaction_Queue *GetRarityReadTransactionQueue(flash_channel_ID_type, flash_chip_ID_type, flash_die_ID_type) override;

	void PrintRAINGroupQueueStats(int) override;
	void RemoveTransactionFromQueue(NVM_Transaction_Flash *) override;

	void RAIN_Reconstruct_SIMP(NVM::FlashMemory::Flash_Chip *chip_in_rain);
	void RAIN_Reconstruct_AIMP(NVM::FlashMemory::Flash_Chip *chip_in_rain);

	void Process_Transaction_Failure(NVM_Transaction_Flash *) override;

	Transaction_List_Type next_transaction_type(NVM::FlashMemory::Flash_Chip *chip) {
		return TSU_Base::next_transaction_type(chip);
	}
	std::pair<int, int> ****line_buffer;
private:
	Flash_Transaction_Queue ****UserReadTRQueue;
	Flash_Transaction_Queue ****UserWriteTRQueue;
	Flash_Transaction_Queue ****GCReadTRQueue;
	Flash_Transaction_Queue ****GCWriteTRQueue;
	Flash_Transaction_Queue ****GCEraseTRQueue;
	Flash_Transaction_Queue ****MappingReadTRQueue;
	Flash_Transaction_Queue ****MappingWriteTRQueue;
	Flash_Transaction_Queue ****RepairReadTRQueue;

	bool service_read_transaction(NVM::FlashMemory::Flash_Chip *chip);
	bool service_write_transaction(NVM::FlashMemory::Flash_Chip *chip);
	bool service_erase_transaction(NVM::FlashMemory::Flash_Chip *chip);

	void insert_read_for_alignment(Flash_Transaction_Queue* queue, NVM_Transaction_Flash* transaction);

	void RAID_Construct(NVM_Transaction_Flash_RD* transaction);

	bool Out_of_order_execution{false};

	inline int user_read_get_chip_queue_size(int channel_id, int chip_id) {
		int qsz = 0;
		for (int die_id = 0; die_id < die_no_per_chip; die_id++) {
			for (int plane_id = 0; plane_id < plane_no_per_die; plane_id++) {
				qsz += UserReadTRQueue[channel_id][chip_id][die_id][plane_id].size();
			}
		}

		return qsz;
	}

	inline int user_write_get_chip_queue_size(int channel_id, int chip_id) {
		int qsz = 0;
		for (int die_id = 0; die_id < die_no_per_chip; die_id++) {
			for (int plane_id = 0; plane_id < plane_no_per_die; plane_id++) {
				qsz += UserWriteTRQueue[channel_id][chip_id][die_id][plane_id].size();
			}
		}

		return qsz;
	}

	inline int repair_read_get_chip_queue_size(int channel_id, int chip_id) {
		int qsz = 0;
		for (int die_id = 0; die_id < die_no_per_chip; die_id++) {
			for (int plane_id = 0; plane_id < plane_no_per_die; plane_id++) {
				qsz += RepairReadTRQueue[channel_id][chip_id][die_id][plane_id].size();
			}
		}

		return qsz;
	}

	inline int gc_read_get_chip_queue_size(int channel_id, int chip_id) {
		int qsz = 0;
		for (int die_id = 0; die_id < die_no_per_chip; die_id++) {
			for (int plane_id = 0; plane_id < plane_no_per_die; plane_id++) {
				qsz += GCReadTRQueue[channel_id][chip_id][die_id][plane_id].size();
			}
		}

		return qsz;
	}

	inline int gc_write_get_chip_queue_size(int channel_id, int chip_id) {
		int qsz = 0;
		for (int die_id = 0; die_id < die_no_per_chip; die_id++) {
			for (int plane_id = 0; plane_id < plane_no_per_die; plane_id++) {
				qsz += GCWriteTRQueue[channel_id][chip_id][die_id][plane_id].size();
			}
		}

		return qsz;
	}

	inline int gc_erase_get_chip_queue_size(int channel_id, int chip_id) {
		int qsz = 0;
		for (int die_id = 0; die_id < die_no_per_chip; die_id++) {
			for (int plane_id = 0; plane_id < plane_no_per_die; plane_id++) {
				qsz += GCEraseTRQueue[channel_id][chip_id][die_id][plane_id].size();
			}
		}

		return qsz;
	}

	inline int mapping_read_get_chip_queue_size(int channel_id, int chip_id) {
		int qsz = 0;
		for (int die_id = 0; die_id < die_no_per_chip; die_id++) {
			for (int plane_id = 0; plane_id < plane_no_per_die; plane_id++) {
				qsz += MappingReadTRQueue[channel_id][chip_id][die_id][plane_id].size();
			}
		}

		return qsz;
	}

	inline int mapping_write_get_chip_queue_size(int channel_id, int chip_id) {
		int qsz = 0;
		for (int die_id = 0; die_id < die_no_per_chip; die_id++) {
			for (int plane_id = 0; plane_id < plane_no_per_die; plane_id++) {
				qsz += MappingWriteTRQueue[channel_id][chip_id][die_id][plane_id].size();
			}
		}

		return qsz;
	}
};
} // namespace SSD_Components

#endif // TSU_OUTOFORDER_H
