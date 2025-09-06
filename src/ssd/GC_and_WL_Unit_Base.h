#ifndef GC_AND_WL_UNIT_BASE_H
#define GC_AND_WL_UNIT_BASE_H

#include "../sim/Sim_Object.h"
#include "../nvm_chip/flash_memory/Flash_Chip.h"
#include "../nvm_chip/flash_memory/Physical_Page_Address.h"
#include "Address_Mapping_Unit_Base.h"
#include "Flash_Block_Manager_Base.h"
#include "TSU_Base.h"
#include "NVM_PHY_ONFI.h"


namespace SSD_Components
{
	enum class GC_Block_Selection_Policy_Type {
		GREEDY,
		RGA,						/*The randomized-greedy algorithm described in: "B. Van Houdt, A Mean Field Model
									for a Class of Garbage Collection Algorithms in Flash - based Solid State Drives,
									SIGMETRICS, 2013" and "Stochastic Modeling of Large-Scale Solid-State Storage
									Systems: Analysis, Design Tradeoffs and Optimization, SIGMETRICS, 2013".*/
		RANDOM, RANDOM_P, RANDOM_PP,/*The RANDOM, RANDOM+, and RANDOM++ algorithms described in: "B. Van Houdt, A Mean
									Field Model  for a Class of Garbage Collection Algorithms in Flash - based Solid
									State Drives, SIGMETRICS, 2013".*/
		FIFO						/*The FIFO algortihm described in P. Desnoyers, "Analytic  Modeling  of  SSD Write
									Performance, SYSTOR, 2012".*/
	};

	class Address_Mapping_Unit_Base;
	class Flash_Block_Manager_Base;
	class TSU_Base;
	class NVM_PHY_ONFI;
	class SuperblockBookKeepingType;
	class PlaneBookKeepingType;
	class Block_Pool_Slot_Type;
	enum class Address_Allocation_Mode;
	class AddressMappingDomain;

	/*
	* This class implements thet the Garbage Collection and Wear Leveling module of MQSim.
	*/
	class GC_and_WL_Unit_Base : public MQSimEngine::Sim_Object
	{
		friend class Flash_Block_Manager_Base;
	public:
		GC_and_WL_Unit_Base(const sim_object_id_type& id, 
			Address_Mapping_Unit_Base* address_mapping_unit, Flash_Block_Manager_Base* block_manager, TSU_Base* tsu, NVM_PHY_ONFI* flash_controller,
			GC_Block_Selection_Policy_Type block_selection_policy, double gc_threshold,	bool preemptible_gc_enabled, double gc_hard_threshold,
			unsigned int channel_count, unsigned int chip_no_per_channel, unsigned int die_no_per_chip, unsigned int plane_no_per_die,
			unsigned int block_no_per_plane, unsigned int page_no_per_block, unsigned int sector_no_per_page,
			bool use_copyback, double rho, unsigned int max_ongoing_gc_reqs_per_plane,
			bool dynamic_wearleveling_enabled, bool static_wearleveling_enabled, unsigned int static_wearleveling_threshold, int seed);
		void Setup_triggers();
		void Start_simulation();
		void Validate_simulation_config();
		void Execute_simulator_event(MQSimEngine::Sim_Event*);

		virtual bool GC_is_in_urgent_mode(const NVM::FlashMemory::Flash_Chip*) = 0;
		virtual void Static_Check_GC_Required(const unsigned int BlockPoolSize, const NVM::FlashMemory::Physical_Page_Address& planeAddress) = 0; // For static address allocation
		virtual void Superblock_Check_GC_Required() = 0; // For superblock dynamic address allocation
		virtual void DoGC_To_Warmup(SSD_Components::AddressMappingDomain **) = 0;
		virtual void DoGC_To_Warmup_Copyback(SSD_Components::AddressMappingDomain **) = 0;
		GC_Block_Selection_Policy_Type Get_gc_policy();
		unsigned int Get_GC_policy_specific_parameter();//Returns the parameter specific to the GC block selection policy: threshold for random_pp, set_size for RGA
		unsigned int Get_minimum_number_of_free_pages_before_GC();
		bool Use_dynamic_wearleveling();
		bool Use_static_wearleveling();
		bool Stop_servicing_writes(const NVM::FlashMemory::Physical_Page_Address& plane_address);
		void SetAddressAllocationMode(Address_Allocation_Mode mode);
		unsigned int Get_ongoing_reclaiming_blocks() { return ongoing_reclaiming_superblocks.size(); };
		void Increment_ongoing_reclaiming_blocks(unsigned ID) { ongoing_reclaiming_superblocks.push_back(ID); };
		void Decrement_ongoing_reclaiming_blocks(unsigned ID) { 
			for (auto it = ongoing_reclaiming_superblocks.begin(); it != ongoing_reclaiming_superblocks.end(); it++) {
				if (*it == ID) {
					ongoing_reclaiming_superblocks.erase(it);
					return;
				}
			}

			PRINT_ERROR("The Superblock is NOT IN GC!");
		 };

		// If customized token-based GC is preferred, the following functions should be virtual and realized in the derived class
		virtual bool Consume_token() = 0;
		virtual bool Produce_token() = 0;
		bool Is_Token_Based_GC() { return token_based_gc_; };

		virtual void MROW_Copyback_GC_Impl(NVM_Transaction_Flash* transaction, bool trigger_gc) = 0;

		virtual void Handle_Metadata_Read() = 0;

	protected:
		GC_Block_Selection_Policy_Type block_selection_policy;
		static GC_and_WL_Unit_Base * _my_instance;
		Address_Mapping_Unit_Base* address_mapping_unit;
		Flash_Block_Manager_Base* block_manager;
		TSU_Base* tsu;
		NVM_PHY_ONFI* flash_controller;
		bool force_gc;
		double gc_threshold;//As the ratio of free pages to the total number of physical pages
		unsigned int block_pool_gc_threshold;
		static void handle_transaction_serviced_signal_from_PHY(NVM_Transaction_Flash* transaction);
		bool is_safe_gc_wl_candidate(const PlaneBookKeepingType* pbke, const flash_block_ID_type gc_wl_candidate_block_id);//Checks if block_address is a safe candidate for gc execution, i.e., 1) it is not a write frontier, and 2) there is no ongoing program operation
		bool check_static_wl_required(const NVM::FlashMemory::Physical_Page_Address plane_address);
		void run_static_wearleveling(const NVM::FlashMemory::Physical_Page_Address plane_address);
		bool use_copyback;
		bool dynamic_wearleveling_enabled;
		bool static_wearleveling_enabled;
		unsigned int static_wearleveling_threshold;

		//Used to implement: "Preemptible I/O Scheduling of Garbage Collection for Solid State Drives", TCAD 2013.
		bool preemptible_gc_enabled;
		double gc_hard_threshold;
		unsigned int block_pool_gc_hard_threshold;
		unsigned int max_ongoing_gc_reqs_per_plane;//This value has two important usages: 1) maximum number of concurrent gc operations per plane, and 2) the value that determines urgent GC execution when there is a shortage of flash blocks. If the block bool size drops below this value, all incomming user writes should be blocked
		std::vector<unsigned int> ongoing_reclaiming_superblocks;

		//Following variabels are used based on the type of GC block selection policy
		unsigned int rga_set_size;//The number of random flash blocks that are radnomly selected 
		Utils::RandomGenerator random_generator;
		std::queue<Block_Pool_Slot_Type*> block_usage_fifo;
		unsigned int random_pp_threshold;

		unsigned int channel_count;
		unsigned int chip_no_per_channel;
		unsigned int die_no_per_chip;
		unsigned int plane_no_per_die;
		unsigned int block_no_per_plane;
		unsigned int pages_no_per_block;
		unsigned int sector_no_per_page;
		unsigned int sector_no_per_subpage;
		/* Superblock and Static Switch. */
		Address_Allocation_Mode allocation_mode; /* STATIC is default allocation mode of MQSim. */

		bool token_based_gc_{false}; // use token-based GC (not adapted for MROW copyback-based GC).
		int64_t token{0};

		const uint32_t L1_INC_TOKENS{1};
		const uint32_t L2_INC_TOKENS{5}, L3_INC_TOKENS{15}, LMAX_INC_TOKENS{UINT32_MAX};
		const double L2_THRESHOLD{0.1}, L3_THRESHOLD{0.01};
		const int LMAX_THRESHOLD{2}; // LMAX_THRESHOLD is in the unit of free blocks, not in the ratio of free blocks.
	};
}

#endif // !GC_AND_WL_UNIT_BASE_H
