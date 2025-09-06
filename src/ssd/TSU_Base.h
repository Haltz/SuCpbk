#ifndef TSU_H
#define TSU_H

#include <algorithm>
#include <list>

#include "../nvm_chip/flash_memory/Flash_Chip.h"
#include "../sim/Sim_Defs.h"
#include "../sim/Sim_Object.h"
#include "../sim/Sim_Reporter.h"
#include "../sim/Sim_Event.h"
#include "FTL.h"
#include "Flash_Transaction_Queue.h"
#include "NVM_PHY_ONFI_NVDDR2.h"

#include <execinfo.h>
#include <cxxabi.h>
#include <dlfcn.h>
#include <cstdlib>

#include <Flash_Chip.h>

#define ChipLevelQueue (true)
namespace SSD_Components {
enum class Flash_Scheduling_Type { OUT_OF_ORDER, PRIORITY_OUT_OF_ORDER, FLIN };
enum class Transaction_List_Type { READ, WRITE, ERASE, UNINITIALIZED };
class FTL;

enum class TSU_EventType {
	SERVICED_FROM_PARAWRITE_BUFFER,
};

class TSU_Base : public MQSimEngine::Sim_Object {
  public:
    TSU_Base(const sim_object_id_type &id, FTL *ftl, NVM_PHY_ONFI_NVDDR2 *NVMController, Flash_Scheduling_Type Type, unsigned int Channel_no,
             unsigned int chip_no_per_channel, unsigned int DieNoPerChip, unsigned int PlaneNoPerDie, bool EraseSuspensionEnabled,
             bool ProgramSuspensionEnabled, sim_time_type WriteReasonableSuspensionTimeForRead, sim_time_type EraseReasonableSuspensionTimeForRead,
             sim_time_type EraseReasonableSuspensionTimeForWrite, bool IRA_Command_Combination, bool QuickTransfer);
    virtual ~TSU_Base();
    void Setup_triggers();

    void Start_simulation();
    void Execute_simulator_event(MQSimEngine::Sim_Event*);

    /*When an MQSim needs to send a set of transactions for execution, the following
     * three funcitons should be invoked in this order:
     * Prepare_for_transaction_submit()
     * Submit_transaction(transaction)
     * .....
     * Submit_transaction(transaction)
     * Schedule()
     *
     * The above mentioned mechanism helps to exploit die-level and plane-level parallelism.
     * More precisely, first the transactions are queued and then, when the Schedule function
     * is invoked, the TSU has that opportunity to schedule them together to exploit multiplane
     * and die-interleaved execution.
     */
    void Prepare_for_transaction_submit() {
        opened_scheduling_reqs++;
        if (opened_scheduling_reqs > 1) {
            return;
        }
        transaction_receive_slots.clear();
    }

    inline void Submit_transaction(NVM_Transaction_Flash *transaction) {
        transaction_receive_slots.push_back(transaction);
    }

    /* Shedules the transactions currently stored in inputTransactionSlots. The transactions could
     * be mixes of reads, writes, and erases.
     */
    virtual void Schedule() = 0;
    virtual void Report_results_in_XML(std::string name_prefix, Utils::XmlWriter &xmlwriter);

    virtual Flash_Transaction_Queue *GetRarityReadTransactionQueue(flash_channel_ID_type, flash_chip_ID_type, flash_die_ID_type) {
        return nullptr;
    }

    virtual void PrintRAINGroupQueueStats(int) {}
    virtual void RemoveTransactionFromQueue(NVM_Transaction_Flash *) {
        ERRO("TSU::RemoveTransactionFromQueue is not implemented for this TSU type!");
    }

    virtual void Process_Transaction_Failure(NVM_Transaction_Flash *transaction) {
        ERRO("TSU::Process_Transaction_Failure is not implemented for this TSU type!");
    }

    const bool IMP = true; // Independent Multiplane Read.
    bool asyncIMP = true;
    bool RLVA = true;
    bool RC = true;
    bool LowPageFirst = true;

    /* Used to record the wasted time with IMP. */
    uint64_t total_read_time{0}, underutilized_read_time{0};
    uint64_t ParaCommandsNr[1024]; /* Each type of command of different parallelism has a slot. */
    uint64_t NumOfIMPCommandType[1024]; // How many commands for each type of command (LSB, CLSB, CHSB, MSB Commands)
    uint64_t IdletimeOfIMPCommandType[1024]; // How much idle time contributed by each type of command (LSB, CLSB, CHSB, MSB Commands)

    int ****AIMP_Read_Transaction_OnPlane_Indicator;
    sim_time_type ****AIMP_Read_Transaction_OnPlane_Expected_Finish_Time;
    int ***AIMP_Write_Erase_Transaction_OnDie_Counter;

  protected:
    FTL *ftl;
    NVM_PHY_ONFI_NVDDR2 *_NVMController;
    Flash_Scheduling_Type type;
    unsigned int channel_count;
    unsigned int chip_no_per_channel;
    unsigned int die_no_per_chip;
    unsigned int plane_no_per_die;
    bool eraseSuspensionEnabled, programSuspensionEnabled;
    sim_time_type writeReasonableSuspensionTimeForRead;
    sim_time_type eraseReasonableSuspensionTimeForRead; // the time period
    sim_time_type eraseReasonableSuspensionTimeForWrite;
    flash_chip_ID_type *Round_robin_turn_of_channel; // Used for round-robin service of the chips in channels

    uint64_t issued_recs_cnt{0}, serviced_recs_cnt{0}, unnecessary_read{0}; // reconstruct txns counter
	std::unordered_map<PPA_type, NVM_Transaction_Flash *> read_access_merge_pool; // used to merge subpage read.

    static TSU_Base *_my_instance;
    std::list<NVM_Transaction_Flash *> transaction_receive_slots;  // Stores the transactions that are received for sheduling
    std::list<NVM_Transaction_Flash *> transaction_dispatch_slots; // Used to submit transactions to the channel controller
    virtual bool service_read_transaction(NVM::FlashMemory::Flash_Chip *chip) = 0;
    virtual bool service_write_transaction(NVM::FlashMemory::Flash_Chip *chip) = 0;
    virtual bool service_erase_transaction(NVM::FlashMemory::Flash_Chip *chip) = 0;
    bool issue_command_to_chip(Flash_Transaction_Queue *sourceQueue1, Flash_Transaction_Queue *sourceQueue2, Transaction_Type transactionType,
                               bool suspensionRequired);
    static void handle_transaction_serviced_signal_from_PHY(NVM_Transaction_Flash *transaction);
    static void handle_channel_idle_signal(flash_channel_ID_type);
    static void handle_chip_idle_signal(NVM::FlashMemory::Flash_Chip *chip);
    int opened_scheduling_reqs;
    virtual Transaction_List_Type next_transaction_type(NVM::FlashMemory::Flash_Chip *chip) {
        /* Un-implemented. */
        return Transaction_List_Type::UNINITIALIZED;
    };

    void process_chip_requests(NVM::FlashMemory::Flash_Chip *chip) {
        if (!_my_instance->service_read_transaction(chip)) {
            if (!_my_instance->service_write_transaction(chip)) {
                _my_instance->service_erase_transaction(chip);
            }
        }
    }

    inline void CountPageTypeReadAccess(NVM_Transaction_Flash *rt) {
        PageTypeAccessCounter[NVM::FlashMemory::Flash_Chip::GetPageType(rt->Address.PageID)]++;
    }

  private:
    bool transaction_is_ready(NVM_Transaction_Flash *transaction) {
        switch (transaction->Type) {
        case Transaction_Type::READ:
            return true;
        case Transaction_Type::WRITE:
            return static_cast<NVM_Transaction_Flash_WR *>(transaction)->RelatedRead == NULL;
        case Transaction_Type::ERASE:
            return static_cast<NVM_Transaction_Flash_ER *>(transaction)->page_movements == 0;
        default:
            return true;
        }
    }

    void Select_Transactions_For_Multiplane(Flash_Transaction_Queue *sourceQueue, unsigned int &planeVector, flash_die_ID_type dieID, Transaction_Type transactionType, std::vector<std::pair<Flash_Transaction_Queue *, Flash_Transaction_Queue::iterator>> &tran_slots);
    void Select_Transactions_For_Multiplane_NoRLV(Flash_Transaction_Queue *sourceQueue, unsigned int &planeVector, flash_die_ID_type dieID, Transaction_Type transactionType, std::vector<std::pair<Flash_Transaction_Queue *, Flash_Transaction_Queue::iterator>> &tran_slots);

    std::vector<uint64_t> PageTypeAccessCounter{std::vector<uint64_t>(8, 0)};
};
} // namespace SSD_Components

#endif // TSU_H
