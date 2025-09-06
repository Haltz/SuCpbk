#ifndef BLOCK_POOL_MANAGER_BASE_H
#define BLOCK_POOL_MANAGER_BASE_H

#include <list>
#include <cstdint>
#include <queue>
#include <set>
#include "../nvm_chip/flash_memory/FlashTypes.h"
#include "../nvm_chip/flash_memory/Physical_Page_Address.h"
#include "GC_and_WL_Unit_Base.h"
#include "Address_Mapping_Unit_Base.h"
#include "../nvm_chip/flash_memory/FlashTypes.h"

namespace SSD_Components
{
#define All_VALID_PAGE 0x0000000000000000ULL
	/*
	* Block_Service_Status is used to impelement a state machine for each physical block in order to
	* eliminate race conditions between GC page movements and normal user I/O requests.
	* Allowed transitions:
	* 1: IDLE -> GC, IDLE -> USER
	* 2: GC -> IDLE, GC -> GC_UWAIT
	* 3: USER -> IDLE, USER -> GC_USER
	* 4: GC_UWAIT -> GC, GC_UWAIT -> GC_UWAIT
	* 5: GC_USER -> GC
	*/
	enum class Block_Service_Status {IDLE, GC_WL, USER, GC_USER, GC_UWAIT, GC_USER_UWAIT};

	enum class Address_Allocation_Mode {UNKNOWN, STATIC, SUPERBLOCK_LEVEL};

	class Block_Pool_Slot_Type;
	class GC_and_WL_Unit_Base;
	class Address_Mapping_Unit_Base;
	class FTL;
	class Flash_Block_Manager_Base;
	
	class SuperblockBookKeepingType
	{
	public:
		unsigned int Total_pages_count;
		unsigned int Free_pages_count;
		unsigned int Valid_pages_count;
		unsigned int Invalid_pages_count;
		unsigned int ongoing_erase_transactions;
		unsigned int ongoing_program_transactions;
		unsigned int ongoing_read_transactions;
		unsigned int ID;
		bool allocated{false};
		Block_Pool_Slot_Type***** erase_blocks; // Record the individual block ids.
		stream_id_type Stream_id;

		void Reset_wf();
		NVM::FlashMemory::Physical_Page_Address Get_wf() { return wf_addr; }
		NVM::FlashMemory::Physical_Page_Address Get_last_written_wf() { return last_written_wf_addr_; }
		NVM::FlashMemory::Physical_Page_Address Allocate_write_address(const NVM::FlashMemory::Physical_Page_Address *column_address_constraint);
		bool Is_having_ongoing_program() { return ongoing_program_transactions > 0; }
		bool Is_having_ongoing_gc() { return ongoing_erase_transactions > 0; }
		void SetFlashBlockManager(Flash_Block_Manager_Base *fbm) { fbm_ = fbm; }
		// void SetPlaneManager(PlaneBookKeepingType ****plane_manager) { plane_manager_ = plane_manager; }
		void PassConf(unsigned chnl, unsigned chip, unsigned die, unsigned plane, unsigned block, unsigned page);

		void Inc_valid_page_counter(const NVM::FlashMemory::Physical_Page_Address &addr);
		void Invalidate_page_in_superblock(const NVM::FlashMemory::Physical_Page_Address &addr);
		void advance_write_frontier();

		bool is_addr_allocated(const NVM::FlashMemory::Physical_Page_Address &addr);
	private:
		NVM::FlashMemory::Physical_Page_Address wf_addr, last_written_wf_addr_;
		unsigned int channel_count;
		unsigned int chip_no_per_channel;
		unsigned int die_no_per_chip;
		unsigned int plane_no_per_die;
		unsigned int block_no_per_plane;
		unsigned int pages_no_per_block;

		Flash_Block_Manager_Base *fbm_{nullptr};
	};

	class Block_Pool_Slot_Type
	{
	public:
		flash_block_ID_type BlockID;
		// Notice it is at the subpage level. So for a 128-pages block, the end current_page_write_index is 512 (assume subpages are 4).
		flash_page_ID_type Current_page_write_index;
		int *current_subpage_write_index;
		Block_Service_Status Current_status;
		unsigned int Invalid_page_count;
		unsigned int Erase_count;
		static unsigned int Page_vector_size;
		uint64_t* Invalid_page_bitmap;//A bit sequence that keeps track of valid/invalid status of pages in the block. A "0" means valid, and a "1" means invalid.
		stream_id_type Stream_id = NO_STREAM;
		bool Holds_mapping_data = false;
		bool Has_ongoing_gc_wl = false;
		NVM_Transaction_Flash_ER* Erase_transaction;
		bool Hot_block = false;//Used for hot/cold separation mentioned in the "On the necessity of hot and cold data identification to reduce the write amplification in flash-based SSDs", Perf. Eval., 2014.
		int Ongoing_user_read_count;
		int Ongoing_user_program_count;
		void Erase();
		SuperblockBookKeepingType *sbke; /* Represent its upper superblock. Only used for superblock dynamic address alloaction. */
	};

	class PlaneBookKeepingType
	{
	public:
		unsigned int Total_pages_count;
		unsigned int Free_pages_count;
		unsigned int Valid_pages_count;
		unsigned int Invalid_pages_count;
		Block_Pool_Slot_Type* Blocks;
		std::multimap<unsigned int, Block_Pool_Slot_Type*> Free_block_pool;
		Block_Pool_Slot_Type** Data_wf, ** GC_wf; //The write frontier blocks for data and GC pages. MQSim adopts Double Write Frontier approach for user and GC writes which is shown very advantages in: B. Van Houdt, "On the necessity of hot and cold data identification to reduce the write amplification in flash - based SSDs", Perf. Eval., 2014
		Block_Pool_Slot_Type** Translation_wf; //The write frontier blocks for translation GC pages
		std::queue<flash_block_ID_type> Block_usage_history;//A fifo queue that keeps track of flash blocks based on their usage history
		std::set<flash_block_ID_type> Ongoing_erase_operations;
		Block_Pool_Slot_Type* Get_a_free_block(stream_id_type stream_id, bool for_mapping_data);
		unsigned int Get_free_block_pool_size();
		void Check_bookkeeping_correctness(const NVM::FlashMemory::Physical_Page_Address& plane_address);
		void Add_to_free_block_pool(Block_Pool_Slot_Type* block, bool consider_dynamic_wl);
	};

	class Flash_Block_Manager_Base
	{
		friend class Address_Mapping_Unit_Page_Level;
		friend class Address_Mapping_Unit_Superblock;
		friend class GC_and_WL_Unit_Page_Level;
		friend class GC_and_WL_Unit_Base;
	public:
		Flash_Block_Manager_Base(GC_and_WL_Unit_Base* gc_and_wl_unit, Address_Mapping_Unit_Base* address_mapping_unit, unsigned int max_allowed_block_erase_count, unsigned int total_concurrent_streams_no,
			unsigned int channel_count, unsigned int chip_no_per_channel, unsigned int die_no_per_chip, unsigned int plane_no_per_die,
			unsigned int block_no_per_plane, unsigned int page_no_per_block);
		virtual ~Flash_Block_Manager_Base();
		virtual void Allocate_block_and_page_in_plane_for_user_write(const stream_id_type streamID, NVM::FlashMemory::Physical_Page_Address& address) = 0;
		virtual void Allocate_block_and_page_in_plane_for_gc_normal_write(const stream_id_type streamID, NVM::FlashMemory::Physical_Page_Address& address) = 0;
		virtual void Allocate_block_and_page_in_plane_for_gc_copyback_write(const stream_id_type streamID, NVM::FlashMemory::Physical_Page_Address& address) = 0;
		virtual void Allocate_block_and_page_in_plane_for_translation_write(const stream_id_type streamID, NVM::FlashMemory::Physical_Page_Address& address, bool is_for_gc) = 0;
		virtual void Allocate_Pages_in_block_and_invalidate_remaining_for_preconditioning(const stream_id_type stream_id, const NVM::FlashMemory::Physical_Page_Address& plane_address, std::vector<NVM::FlashMemory::Physical_Page_Address>& page_addresses) = 0;
		virtual void Invalidate_page_in_block(const stream_id_type streamID, const NVM::FlashMemory::Physical_Page_Address& address) = 0;
		virtual void Invalidate_page_in_block_for_preconditioning(const stream_id_type streamID, const NVM::FlashMemory::Physical_Page_Address& address) = 0;
		virtual void Add_erased_block_to_pool(const NVM::FlashMemory::Physical_Page_Address& address) = 0;
		virtual unsigned int Get_pool_size(const NVM::FlashMemory::Physical_Page_Address& plane_address) = 0;
		flash_block_ID_type Get_coldest_block_id(const NVM::FlashMemory::Physical_Page_Address& plane_address);
		unsigned int Get_min_max_erase_difference(const NVM::FlashMemory::Physical_Page_Address& plane_address);
		void Set_GC_and_WL_Unit(GC_and_WL_Unit_Base* );
		void Set_Address_Mapping_Unit(Address_Mapping_Unit_Base*);
		PlaneBookKeepingType* Get_plane_bookkeeping_entry(const NVM::FlashMemory::Physical_Page_Address& plane_address);
		SuperblockBookKeepingType* Get_superblock_bookkeepings() { return superblock_manager; }
		bool Block_has_ongoing_gc_wl(const NVM::FlashMemory::Physical_Page_Address& block_address);//Checks if there is an ongoing gc for block_address
		bool Can_execute_gc_wl(const NVM::FlashMemory::Physical_Page_Address& block_address);//Checks if the gc request can be executed on block_address (there shouldn't be any ongoing user read/program requests targeting block_address)
		void GC_WL_started(const NVM::FlashMemory::Physical_Page_Address& block_address);//Updates the block bookkeeping record
		void GC_WL_finished(const NVM::FlashMemory::Physical_Page_Address& block_address);//Updates the block bookkeeping record
		void Read_transaction_issued(const NVM::FlashMemory::Physical_Page_Address& page_address);//Updates the block bookkeeping record
		void Read_transaction_serviced(const NVM::FlashMemory::Physical_Page_Address& page_address);//Updates the block bookkeeping record
		void Program_transaction_serviced(const NVM::FlashMemory::Physical_Page_Address& page_address);//Updates the block bookkeeping record
		bool Is_having_ongoing_program(const NVM::FlashMemory::Physical_Page_Address& block_address);//Cheks if block has any ongoing program request
		bool Is_subpage_valid(Block_Pool_Slot_Type* block, flash_page_ID_type page_id);//Make the page invalid in the block bookkeeping record
		void SetAddressAllocationMode(Address_Allocation_Mode mode);

		void SetFTL(FTL *ftl) { ftl_ = ftl; }
		FTL *get_ftl() { return ftl_; }
		SuperblockBookKeepingType *Get_wf_superblock() {
			return wf_sblk;
		}

		bool Is_RAIN_EFFIR_mode();
		bool Is_RAIN_mode();

		virtual void Allocate_Page_To_Warmup(const stream_id_type stream_id, NVM::FlashMemory::Physical_Page_Address& page_address) = 0;
		virtual void Allocate_Page_To_Warmup_Copyback(const stream_id_type stream_id, NVM::FlashMemory::Physical_Page_Address& page_address) = 0;
		virtual void Add_Erased_Block_To_Pool_In_Warmup(SuperblockBookKeepingType* gc_erase_sbke) = 0;

		Address_Allocation_Mode GetManagementMode() { return allocation_mode; }
		std::list<NVM::FlashMemory::Physical_Page_Address> parities;
	protected:
		PlaneBookKeepingType ****plane_manager;//Keeps track of plane block usage information
		SuperblockBookKeepingType *superblock_manager; // array of superblocks structs
		GC_and_WL_Unit_Base *gc_and_wl_unit;
		Address_Mapping_Unit_Base *address_mapping_unit;
		unsigned int max_allowed_block_erase_count;
		unsigned int total_concurrent_streams_no;
		unsigned int available_free_superblocks;
		unsigned int channel_count;
		unsigned int chip_no_per_channel;
		unsigned int die_no_per_chip;
		unsigned int plane_no_per_die;
		unsigned int block_no_per_plane;
		unsigned int pages_no_per_block;
		void program_transaction_issued(const NVM::FlashMemory::Physical_Page_Address& page_address);//Updates the block bookkeeping record

		Address_Allocation_Mode allocation_mode{ Address_Allocation_Mode::UNKNOWN }; /* STATIC is default allocation mode of MQSim. */

		/* For superblock-level address allocation */
		SuperblockBookKeepingType *wf_sblk{nullptr};

		FTL *ftl_{nullptr};
	};
}

#endif//!BLOCK_POOL_MANAGER_BASE_H
