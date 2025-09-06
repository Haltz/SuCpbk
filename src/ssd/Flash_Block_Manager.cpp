
#include "../nvm_chip/flash_memory/Physical_Page_Address.h"
#include "Flash_Block_Manager.h"
#include "Stats.h"
#include "Device_Parameter_Set.h"

namespace SSD_Components
{
	Flash_Block_Manager::Flash_Block_Manager(GC_and_WL_Unit_Base* gc_and_wl_unit, Address_Mapping_Unit_Base* address_mapping_unit, unsigned int max_allowed_block_erase_count, unsigned int total_concurrent_streams_no,
		unsigned int channel_count, unsigned int chip_no_per_channel, unsigned int die_no_per_chip, unsigned int plane_no_per_die,
		unsigned int block_no_per_plane, unsigned int page_no_per_block)
		: Flash_Block_Manager_Base(gc_and_wl_unit, address_mapping_unit, max_allowed_block_erase_count, total_concurrent_streams_no, channel_count, chip_no_per_channel, die_no_per_chip,
			plane_no_per_die, block_no_per_plane, page_no_per_block)
	{
	}

	Flash_Block_Manager::~Flash_Block_Manager()
	{
	}

	SuperblockBookKeepingType* Flash_Block_Manager::Allocate_new_superblock(stream_id_type stream_id, bool is_for_gc)
	{
		for (unsigned int id = 0; id < block_no_per_plane; id++) {
			if (superblock_manager[id].Valid_pages_count == 0 && superblock_manager[id].Invalid_pages_count == 0 && !superblock_manager[id].allocated) {
				superblock_manager[id].allocated = true;
				superblock_manager[id].Stream_id = stream_id;

				for (auto chnl_id = 0; chnl_id < channel_count; chnl_id++) {
					for (auto chip_id = 0; chip_id < chip_no_per_channel; chip_id++) {
						for (auto die_id = 0; die_id < die_no_per_chip; die_id++) {
							for (auto plane_id = 0; plane_id < plane_no_per_die; plane_id++) {
								plane_manager[chnl_id][chip_id][die_id][plane_id].Blocks[id].Stream_id = stream_id;
							}
						}
					}
				}

				available_free_superblocks--;
				// INFO("Superblock " << id << " is allocated. Available: " << available_free_superblocks);
				return &superblock_manager[id];
			}
		}

		PRINT_ERROR("Error in Allocate_new_superblock function! There is no free superblock!")
		return nullptr;
	}

	void Flash_Block_Manager::Allocate_Page_To_Warmup(const stream_id_type stream_id, NVM::FlashMemory::Physical_Page_Address& page_address)
	{
		if (allocation_mode != Address_Allocation_Mode::SUPERBLOCK_LEVEL)
			ERRO("The Allocate_Page_To_Warmup function should be called when the device is in superblock mode!");
		if (wf_sblk == nullptr) {
			wf_sblk = Allocate_new_superblock(stream_id, false);
		}
		page_address = wf_sblk->Allocate_write_address(nullptr);

		if (wf_sblk->Get_wf().PageID == pages_no_per_block) {
			if (parities.size() > 0) ERRO("Superblock has unwritten parity addresses.");
			wf_sblk = Allocate_new_superblock(stream_id, false);
		}
	}

	void Flash_Block_Manager::Allocate_Page_To_Warmup_Copyback(const stream_id_type stream_id, NVM::FlashMemory::Physical_Page_Address& page_address)
	{
		if (allocation_mode != Address_Allocation_Mode::SUPERBLOCK_LEVEL)
			ERRO("The Allocate_Page_To_Warmup function should be called when the device is in superblock mode!");
		if (wf_sblk == nullptr) {
			wf_sblk = Allocate_new_superblock(stream_id, false);
		}
		page_address = wf_sblk->Allocate_write_address(&page_address);

		if (wf_sblk->Get_wf().PageID == pages_no_per_block) {
			if (parities.size() > 0) ERRO("Superblock has unwritten parity addresses.");
			wf_sblk = Allocate_new_superblock(stream_id, false);
		}
	}

	void Flash_Block_Manager::Allocate_block_and_page_in_plane_for_user_write(const stream_id_type stream_id, NVM::FlashMemory::Physical_Page_Address& page_address)
	{
		if (allocation_mode == Address_Allocation_Mode::STATIC) {
			PlaneBookKeepingType *plane_record = &plane_manager[page_address.ChannelID][page_address.ChipID][page_address.DieID][page_address.PlaneID];
			plane_record->Valid_pages_count++;
			plane_record->Free_pages_count--;		
			page_address.BlockID = plane_record->Data_wf[stream_id]->BlockID;
			page_address.PageID = plane_record->Data_wf[stream_id]->Current_page_write_index++;
			program_transaction_issued(page_address);

			//The current write frontier block is written to the end
			if (plane_record->Data_wf[stream_id]->Current_page_write_index == pages_no_per_block) {
				//Assign a new write frontier block
				plane_record->Data_wf[stream_id] = plane_record->Get_a_free_block(stream_id, false);
				gc_and_wl_unit->Static_Check_GC_Required(plane_record->Get_free_block_pool_size(), page_address);
			}

			plane_record->Check_bookkeeping_correctness(page_address);
		} else if (allocation_mode == Address_Allocation_Mode::SUPERBLOCK_LEVEL) {
			if (wf_sblk == nullptr) {
				wf_sblk = Allocate_new_superblock(stream_id, false);
			}
			page_address = wf_sblk->Allocate_write_address(nullptr);
			assert(page_address.PageID < pages_no_per_block);
			if (wf_sblk->Get_wf().PageID == pages_no_per_block) {
				wf_sblk = Allocate_new_superblock(stream_id, false);
				gc_and_wl_unit->Superblock_Check_GC_Required();
			}
			program_transaction_issued(page_address);
		} else {
			PRINT_ERROR("Unknown allocation mode!")
		}
	}

	void Flash_Block_Manager::Allocate_block_and_page_in_plane_for_gc_normal_write(const stream_id_type stream_id, NVM::FlashMemory::Physical_Page_Address& page_address)
	{
		if (allocation_mode == Address_Allocation_Mode::STATIC) {
			PlaneBookKeepingType *plane_record = &plane_manager[page_address.ChannelID][page_address.ChipID][page_address.DieID][page_address.PlaneID];
			plane_record->Valid_pages_count++;
			plane_record->Free_pages_count--;		
			page_address.BlockID = plane_record->GC_wf[stream_id]->BlockID;
			page_address.PageID = plane_record->GC_wf[stream_id]->Current_page_write_index++;
			program_transaction_issued(page_address);
			
			//The current write frontier block is written to the end
			if (plane_record->GC_wf[stream_id]->Current_page_write_index == pages_no_per_block) {
				//Assign a new write frontier block
				plane_record->GC_wf[stream_id] = plane_record->Get_a_free_block(stream_id, false);
				gc_and_wl_unit->Static_Check_GC_Required(plane_record->Get_free_block_pool_size(), page_address);
			}
			plane_record->Check_bookkeeping_correctness(page_address);
		} else if (allocation_mode == Address_Allocation_Mode::SUPERBLOCK_LEVEL) {
			if (wf_sblk == nullptr) {
				wf_sblk = Allocate_new_superblock(stream_id, false);
			}
			page_address = wf_sblk->Allocate_write_address(nullptr);
			assert(page_address.PageID < pages_no_per_block);
			if (wf_sblk->Get_wf().PageID == pages_no_per_block) {
				wf_sblk = Allocate_new_superblock(stream_id, false);
				gc_and_wl_unit->Superblock_Check_GC_Required();
			}
			program_transaction_issued(page_address);
		} else {
			PRINT_ERROR("Unknown allocation mode!")
		}
	}

	void Flash_Block_Manager::Allocate_block_and_page_in_plane_for_gc_copyback_write(const stream_id_type stream_id, NVM::FlashMemory::Physical_Page_Address& page_address)
	{
		if (allocation_mode == Address_Allocation_Mode::STATIC) {
			ERRO("For now only support superblock-based copybacl.");
		} else if (allocation_mode == Address_Allocation_Mode::SUPERBLOCK_LEVEL) {
			if (wf_sblk == nullptr) {
				wf_sblk = Allocate_new_superblock(stream_id, false);
			}
			page_address = wf_sblk->Allocate_write_address(&page_address);
			assert(page_address.PageID < pages_no_per_block);
			if (wf_sblk->Get_wf().PageID == pages_no_per_block) {
				wf_sblk = Allocate_new_superblock(stream_id, false);
				gc_and_wl_unit->Superblock_Check_GC_Required();
			}
			program_transaction_issued(page_address);
		} else {
			PRINT_ERROR("Unknown allocation mode!")
		}
	}

	void Flash_Block_Manager::Allocate_Pages_in_block_and_invalidate_remaining_for_preconditioning(const stream_id_type stream_id, const NVM::FlashMemory::Physical_Page_Address& plane_address, std::vector<NVM::FlashMemory::Physical_Page_Address>& page_addresses)
	{
		if (allocation_mode == Address_Allocation_Mode::SUPERBLOCK_LEVEL) {
			PRINT_ERROR("The Allocate_Pages_in_block_and_invalidate_remaining_for_preconditioning function is not implemented for the SUPERBLOCK_LEVEL allocation mode!")
		}
	}

	void Flash_Block_Manager::Allocate_block_and_page_in_plane_for_translation_write(const stream_id_type streamID, NVM::FlashMemory::Physical_Page_Address& page_address, bool is_for_gc)
	{
		if (allocation_mode == Address_Allocation_Mode::SUPERBLOCK_LEVEL) {
			PRINT_ERROR("The Allocate_block_and_page_in_plane_for_translation_write function is not implemented for the SUPERBLOCK_LEVEL allocation mode!")
		}
	}

	void Flash_Block_Manager::Invalidate_page_in_block(const stream_id_type stream_id, const NVM::FlashMemory::Physical_Page_Address& page_address)
	{
		if (allocation_mode == Address_Allocation_Mode::STATIC) {
			PlaneBookKeepingType* plane_record = &plane_manager[page_address.ChannelID][page_address.ChipID][page_address.DieID][page_address.PlaneID];

			if (plane_record->Blocks[page_address.BlockID].Stream_id != stream_id) {
				PRINT_ERROR("Inconsistent status in the Invalidate_page_in_block function! The accessed block is not allocated to stream " << stream_id)
			}

			plane_record->Invalid_pages_count++;
			plane_record->Valid_pages_count--;
			plane_record->Blocks[page_address.BlockID].Invalid_page_count++;
			if (!Is_subpage_valid(&plane_record->Blocks[page_address.BlockID], page_address.PageID * Device_Parameter_Set::SubpagesPerPage + page_address.SubpageID)) {
				PRINT_ERROR("The page to be invalidated is not valid!")
			}
			uint64_t pgid = page_address.PageID * Device_Parameter_Set::SubpagesPerPage + page_address.SubpageID;
			plane_record->Blocks[page_address.BlockID].Invalid_page_bitmap[pgid / 64] |= (((uint64_t)0x1) << (pgid % 64));
		} else if (allocation_mode == Address_Allocation_Mode::SUPERBLOCK_LEVEL) {
			SuperblockBookKeepingType *sbke = &superblock_manager[page_address.BlockID];
			if (sbke->Stream_id != stream_id) {
				PRINT_ERROR("Inconsistent status in the Invalidate_page_in_block function! The accessed block is not allocated to stream " << stream_id)
			}
			sbke->Invalidate_page_in_superblock(page_address);
			PlaneBookKeepingType* plane_record = &plane_manager[page_address.ChannelID][page_address.ChipID][page_address.DieID][page_address.PlaneID];
		} else {
			PRINT_ERROR("Unknown allocation mode!")
		}
	}

	inline void Flash_Block_Manager::Invalidate_page_in_block_for_preconditioning(const stream_id_type stream_id, const NVM::FlashMemory::Physical_Page_Address& page_address)
	{
		if (allocation_mode == Address_Allocation_Mode::SUPERBLOCK_LEVEL) {
			PRINT_ERROR("The Invalidate_page_in_block_for_preconditioning function is not implemented for the SUPERBLOCK_LEVEL allocation mode!")
		}
	}

	void Flash_Block_Manager::Add_Erased_Block_To_Pool_In_Warmup(SuperblockBookKeepingType* gc_erase_sbke)
	{
		NVM::FlashMemory::Physical_Page_Address block_address = {0, 0, 0, 0, gc_erase_sbke->ID, 0, 0};
		for (flash_channel_ID_type ch = 0; ch < channel_count; ch++) {
			for (flash_chip_ID_type c = 0; c < chip_no_per_channel; c++) {
				for (flash_die_ID_type d = 0; d < die_no_per_chip; d++) {
					for (flash_plane_ID_type p = 0; p < plane_no_per_die; p++) {
						block_address.ChannelID = ch;
						block_address.ChipID = c;
						block_address.DieID = d;
						block_address.PlaneID = p;

						/* Print plane valid/invalid/free pages. */
						PlaneBookKeepingType *plane_record = &plane_manager[block_address.ChannelID][block_address.ChipID][block_address.DieID][block_address.PlaneID];

						/* Erase. */
						Block_Pool_Slot_Type* block = &(plane_record->Blocks[block_address.BlockID]);
						plane_record->Free_pages_count += block->Invalid_page_count;
						plane_record->Invalid_pages_count -= block->Invalid_page_count;

						Stats::Block_erase_histogram[block_address.ChannelID][block_address.ChipID][block_address.DieID][block_address.PlaneID][block->Erase_count]--;
						block->Erase();
						Stats::Block_erase_histogram[block_address.ChannelID][block_address.ChipID][block_address.DieID][block_address.PlaneID][block->Erase_count]++;
						plane_record->Add_to_free_block_pool(block, gc_and_wl_unit->Use_dynamic_wearleveling());
						plane_record->Check_bookkeeping_correctness(block_address);
					}
				}
			}
		}

		gc_erase_sbke->allocated = false;
		gc_erase_sbke->Free_pages_count = channel_count * chip_no_per_channel * die_no_per_chip * plane_no_per_die * pages_no_per_block * Device_Parameter_Set::SubpagesPerPage;
		gc_erase_sbke->Valid_pages_count = 0;
		gc_erase_sbke->Invalid_pages_count = 0;
		gc_erase_sbke->Reset_wf();
		gc_erase_sbke->Stream_id = NO_STREAM;

		available_free_superblocks++;
	}

	void Flash_Block_Manager::Add_erased_block_to_pool(const NVM::FlashMemory::Physical_Page_Address& block_address)
	{
		PlaneBookKeepingType *plane_record = &plane_manager[block_address.ChannelID][block_address.ChipID][block_address.DieID][block_address.PlaneID];
		Block_Pool_Slot_Type* block = &(plane_record->Blocks[block_address.BlockID]);
		plane_record->Free_pages_count += block->Invalid_page_count;
		plane_record->Invalid_pages_count -= block->Invalid_page_count;

		Stats::Block_erase_histogram[block_address.ChannelID][block_address.ChipID][block_address.DieID][block_address.PlaneID][block->Erase_count]--;
		block->Erase();
		Stats::Block_erase_histogram[block_address.ChannelID][block_address.ChipID][block_address.DieID][block_address.PlaneID][block->Erase_count]++;
		plane_record->Add_to_free_block_pool(block, gc_and_wl_unit->Use_dynamic_wearleveling());
		plane_record->Check_bookkeeping_correctness(block_address);

		block->sbke->ongoing_erase_transactions--;
		if (block->sbke->ongoing_erase_transactions == 0) {
			block->sbke->allocated = false;
			block->sbke->Free_pages_count = channel_count * chip_no_per_channel * die_no_per_chip * plane_no_per_die * pages_no_per_block * Device_Parameter_Set::SubpagesPerPage;
			block->sbke->Valid_pages_count = 0;
			block->sbke->Invalid_pages_count = 0;
			block->sbke->Reset_wf();
			block->sbke->Stream_id = NO_STREAM;

			available_free_superblocks++;
			gc_and_wl_unit->Decrement_ongoing_reclaiming_blocks(block->sbke->ID);
		}
	}

	inline unsigned int Flash_Block_Manager::Get_pool_size(const NVM::FlashMemory::Physical_Page_Address& plane_address)
	{
		return (unsigned int) plane_manager[plane_address.ChannelID][plane_address.ChipID][plane_address.DieID][plane_address.PlaneID].Free_block_pool.size();
	}
}
