#include <math.h>
#include <vector>
#include <set>
#include <algorithm>
#include "GC_and_WL_Unit_Page_Level.h"
#include "Flash_Block_Manager.h"
#include "FTL.h"
#include "Device_Parameter_Set.h"

#include "Address_Mapping_Unit_Superblock.h"

namespace SSD_Components
{
	// make sure a | b = 0b1111
	static const std::list<int> mrow_table[0b1111 + 1] = {
		{}, // 0b0000
		{0b1110}, // 0b0001
		{0b1101}, // 0b0010
		{0b1100, 0b1101, 0b1110}, // 0b0011
		{0b1011}, // 0b0100
		{0b1010, 0b1011, 0b1110}, // 0b0101
		{0b1001, 0b1011, 0b1101}, // 0b0110
		{0b1000, 0b1001, 0b1010, 0b1100, 0b1011, 0b1101, 0b1110}, // 0b0111
		{0b0111}, // 0b1000
		{0b0110, 0b0111, 0b1110}, // 0b1001
		{0b0101, 0b0111, 0b1101}, // 0b1010
		{0b0100, 0b0101, 0b0110, 0b1100, 0b0111, 0b1101, 0b1110}, // 0b1011
		{0b0011, 0b0111, 0b1011}, // 0b1100
		{0b0010, 0b0011, 0b0110, 0b1010, 0b0111, 0b1011, 0b1110}, // 0b1101
		{0b0001, 0b0011, 0b0101, 0b1001, 0b0111, 0b1011, 0b1101}, // 0b1110
		{} // 0b1111
	};
	GC_and_WL_Unit_Page_Level::GC_and_WL_Unit_Page_Level(const sim_object_id_type& id,
		Address_Mapping_Unit_Base* address_mapping_unit, Flash_Block_Manager_Base* block_manager, TSU_Base* tsu, NVM_PHY_ONFI* flash_controller, 
		GC_Block_Selection_Policy_Type block_selection_policy, double gc_threshold, bool preemptible_gc_enabled, double gc_hard_threshold,
		unsigned int ChannelCount, unsigned int chip_no_per_channel, unsigned int die_no_per_chip, unsigned int plane_no_per_die,
		unsigned int block_no_per_plane, unsigned int Page_no_per_block, unsigned int sectors_per_page, 
		bool use_copyback, double rho, unsigned int max_ongoing_gc_reqs_per_plane, bool dynamic_wearleveling_enabled, bool static_wearleveling_enabled, unsigned int static_wearleveling_threshold, int seed)
		: GC_and_WL_Unit_Base(id, address_mapping_unit, block_manager, tsu, flash_controller, block_selection_policy, gc_threshold, preemptible_gc_enabled, gc_hard_threshold,
		ChannelCount, chip_no_per_channel, die_no_per_chip, plane_no_per_die, block_no_per_plane, Page_no_per_block, sectors_per_page, use_copyback, rho, max_ongoing_gc_reqs_per_plane, 
			dynamic_wearleveling_enabled, static_wearleveling_enabled, static_wearleveling_threshold, seed)
	{
		rga_set_size = (unsigned int)log2(block_no_per_plane);
		mrow_copyback_gc_attrs = new MROW_Copyback_GC_Attrs(ChannelCount, chip_no_per_channel, die_no_per_chip, plane_no_per_die, Device_Parameter_Set::SubpagesPerPage);
	}
	GC_and_WL_Unit_Page_Level::~GC_and_WL_Unit_Page_Level() {
		delete mrow_copyback_gc_attrs;
	}
	
	bool GC_and_WL_Unit_Page_Level::GC_is_in_urgent_mode(const NVM::FlashMemory::Flash_Chip* chip)
	{
		if (!preemptible_gc_enabled) {
			return block_manager->available_free_superblocks < block_pool_gc_threshold;
		}

		if (allocation_mode == Address_Allocation_Mode::STATIC) {
			NVM::FlashMemory::Physical_Page_Address addr;
			addr.ChannelID = chip->ChannelID; addr.ChipID = chip->ChipID;
			for (unsigned int die_id = 0; die_id < die_no_per_chip; die_id++) {
				for (unsigned int plane_id = 0; plane_id < plane_no_per_die; plane_id++) {
					addr.DieID = die_id; addr.PlaneID = plane_id;
				}
				if (block_manager->Get_pool_size(addr) < block_pool_gc_hard_threshold)
					return true;
			}
		} else if (allocation_mode == Address_Allocation_Mode::SUPERBLOCK_LEVEL) {
			if (block_manager->available_free_superblocks < block_pool_gc_hard_threshold)
				return true;
		} else {
			PRINT_ERROR("Unknown allocation mode!")
		}

		return false;
	}

	void GC_and_WL_Unit_Page_Level::Static_Check_GC_Required(const unsigned int free_block_pool_size, const NVM::FlashMemory::Physical_Page_Address& plane_address)
	{
		if (allocation_mode != Address_Allocation_Mode::STATIC) {
			PRINT_ERROR("The GC unit is working in dynamic allocation mode!")
		}

		if (free_block_pool_size <= block_pool_gc_threshold) {
			flash_block_ID_type gc_candidate_block_id = block_manager->Get_coldest_block_id(plane_address);
			PlaneBookKeepingType* pbke = block_manager->Get_plane_bookkeeping_entry(plane_address);
			bool succ_flag = false;

			if (pbke->Ongoing_erase_operations.size() >= max_ongoing_gc_reqs_per_plane) {
				return;
			}

			switch (block_selection_policy) {
				case SSD_Components::GC_Block_Selection_Policy_Type::GREEDY://Find the set of blocks with maximum number of invalid pages and no free pages
				{
					gc_candidate_block_id = 0;
					for (flash_block_ID_type block_id = 0; block_id < block_no_per_plane; block_id++) {
						if (pbke->Ongoing_erase_operations.find(block_id) != pbke->Ongoing_erase_operations.end()) {
							continue;
						}
						if (pbke->Blocks[block_id].Invalid_page_count >= pbke->Blocks[gc_candidate_block_id].Invalid_page_count
							&& pbke->Blocks[block_id].Current_page_write_index == pages_no_per_block
							&& is_safe_gc_wl_candidate(pbke, block_id)) {
							gc_candidate_block_id = block_id;
							succ_flag = true;
						}
					}
					break;
				}
				case SSD_Components::GC_Block_Selection_Policy_Type::RGA:
				{
					std::set<flash_block_ID_type> random_set;
					while (random_set.size() < rga_set_size) {
						flash_block_ID_type block_id = random_generator.Uniform_uint(0, block_no_per_plane - 1);
						if (pbke->Ongoing_erase_operations.find(block_id) == pbke->Ongoing_erase_operations.end()
							&& is_safe_gc_wl_candidate(pbke, block_id)) {
							random_set.insert(block_id);
							}
					}
					gc_candidate_block_id = *random_set.begin();
					for(auto &block_id : random_set) {
						if (pbke->Blocks[block_id].Invalid_page_count > pbke->Blocks[gc_candidate_block_id].Invalid_page_count
							&& pbke->Blocks[block_id].Current_page_write_index == pages_no_per_block) {
							gc_candidate_block_id = block_id;
						}
					}
					break;
				}
				case SSD_Components::GC_Block_Selection_Policy_Type::RANDOM:
				{
					gc_candidate_block_id = random_generator.Uniform_uint(0, block_no_per_plane - 1);
					unsigned int repeat = 0;

					//A write frontier block should not be selected for garbage collection
					while (!is_safe_gc_wl_candidate(pbke, gc_candidate_block_id) && repeat++ < block_no_per_plane) {
						gc_candidate_block_id = random_generator.Uniform_uint(0, block_no_per_plane - 1);
					}
					break;
				}
				case SSD_Components::GC_Block_Selection_Policy_Type::RANDOM_P:
				{
					gc_candidate_block_id = random_generator.Uniform_uint(0, block_no_per_plane - 1);
					unsigned int repeat = 0;

					//A write frontier block or a block with free pages should not be selected for garbage collection
					while ((pbke->Blocks[gc_candidate_block_id].Current_page_write_index < pages_no_per_block || !is_safe_gc_wl_candidate(pbke, gc_candidate_block_id))
						&& repeat++ < block_no_per_plane) {
						gc_candidate_block_id = random_generator.Uniform_uint(0, block_no_per_plane - 1);
					}
					break;
				}
				case SSD_Components::GC_Block_Selection_Policy_Type::RANDOM_PP:
				{
					gc_candidate_block_id = random_generator.Uniform_uint(0, block_no_per_plane - 1);
					unsigned int repeat = 0;

					//The selected gc block should have a minimum number of invalid pages
					while ((pbke->Blocks[gc_candidate_block_id].Current_page_write_index < pages_no_per_block 
						|| pbke->Blocks[gc_candidate_block_id].Invalid_page_count < random_pp_threshold
						|| !is_safe_gc_wl_candidate(pbke, gc_candidate_block_id))
						&& repeat++ < block_no_per_plane) {
						gc_candidate_block_id = random_generator.Uniform_uint(0, block_no_per_plane - 1);
					}
					break;
				}
				case SSD_Components::GC_Block_Selection_Policy_Type::FIFO:
					gc_candidate_block_id = pbke->Block_usage_history.front();
					pbke->Block_usage_history.pop();
					break;
				default:
					break;
			}

			//This should never happen, but we check it here for safty
			if (pbke->Ongoing_erase_operations.find(gc_candidate_block_id) != pbke->Ongoing_erase_operations.end()) {
				return;
			}

			// no candidate block is suitable. only effective for greedy gc.
			if (succ_flag == false && block_selection_policy == SSD_Components::GC_Block_Selection_Policy_Type::GREEDY) {
				return;
			}

			NVM::FlashMemory::Physical_Page_Address gc_candidate_address(plane_address);
			gc_candidate_address.BlockID = gc_candidate_block_id;
			Block_Pool_Slot_Type* block = &pbke->Blocks[gc_candidate_block_id];

			//No invalid page to erase
			if (block->Current_page_write_index == 0 || block->Invalid_page_count == 0) {
				return;
			}
			
			//Run the state machine to protect against race condition
			block_manager->GC_WL_started(gc_candidate_address);
			pbke->Ongoing_erase_operations.insert(gc_candidate_block_id);
			address_mapping_unit->Set_barrier_for_accessing_physical_block(gc_candidate_address);//Lock the block, so no user request can intervene while the GC is progressing
			// fprintf(stdout, "C%d W%d D%d P%d BlockID %d is picked for GC!\n", gc_candidate_address.ChannelID, gc_candidate_address.ChipID, gc_candidate_address.DieID, gc_candidate_address.PlaneID, gc_candidate_address.BlockID);
			//If there are ongoing requests targeting the candidate block, the gc execution should be postponed
			if (block_manager->Can_execute_gc_wl(gc_candidate_address)) {
				Stats::Total_gc_executions++;
				tsu->Prepare_for_transaction_submit();

				NVM_Transaction_Flash_ER* gc_erase_tr = new NVM_Transaction_Flash_ER(Transaction_Source_Type::GC_WL, pbke->Blocks[gc_candidate_block_id].Stream_id, gc_candidate_address);
				//If there are some valid pages in block, then prepare flash transactions for page movement
				if (block->Current_page_write_index - block->Invalid_page_count > 0) {
					NVM_Transaction_Flash_RD* gc_read = NULL;
					NVM_Transaction_Flash_WR* gc_write = NULL;
					for (flash_page_ID_type pageID = 0; pageID < block->Current_page_write_index; pageID++) {
						if (block_manager->Is_subpage_valid(block, pageID)) {
							Stats::Total_page_movements_for_gc++;
							gc_candidate_address.PageID = pageID;
							LPA_type reverse_lpa = flash_controller->Get_metadata(gc_candidate_address).LPA;
							if (use_copyback) {
								gc_write = new NVM_Transaction_Flash_WR(Transaction_Source_Type::GC_WL, block->Stream_id, sector_no_per_page * SECTOR_SIZE_IN_BYTE,
									reverse_lpa, address_mapping_unit->Convert_address_to_ppa(gc_candidate_address), NULL, 0, NULL, 0, INVALID_TIME_STAMP);
								gc_write->ExecutionMode = WriteExecutionModeType::COPYBACK;
								tsu->Submit_transaction(gc_write);
							} else {
								gc_read = new NVM_Transaction_Flash_RD(Transaction_Source_Type::GC_WL, block->Stream_id, sector_no_per_page * SECTOR_SIZE_IN_BYTE,
									reverse_lpa, address_mapping_unit->Convert_address_to_ppa(gc_candidate_address), gc_candidate_address, NULL, 0, NULL, 0, INVALID_TIME_STAMP);
								gc_write = new NVM_Transaction_Flash_WR(Transaction_Source_Type::GC_WL, block->Stream_id, sector_no_per_page * SECTOR_SIZE_IN_BYTE,
									reverse_lpa, NO_PPA, gc_candidate_address, NULL, 0, gc_read, 0, INVALID_TIME_STAMP);
								gc_write->ExecutionMode = WriteExecutionModeType::SIMPLE;
								gc_write->RelatedErase = gc_erase_tr;
								gc_read->RelatedWrite = gc_write;
								tsu->Submit_transaction(gc_read);//Only the read transaction would be submitted. The Write transaction is submitted when the read transaction is finished and the LPA of the target page is determined
							}
							gc_erase_tr->page_movements++;
						}
					}
				}
				block->Erase_transaction = gc_erase_tr;
				/* Erase transactions will be submitted until all page_movement_activities finishes. */
				// tsu->Submit_transaction(gc_erase_tr);

				tsu->Schedule();
			}
		}
	}

	void GC_and_WL_Unit_Page_Level::DoGC_To_Warmup(SSD_Components::AddressMappingDomain ** domains)
	{
		if (allocation_mode != Address_Allocation_Mode::SUPERBLOCK_LEVEL)
			ERRO("The GC unit is not working in superblock allocation mode!");

		if (Get_ongoing_reclaiming_blocks() >= MAX_ONGOING_SUPERBLOCKS_IN_RECLAIM) {
			return;
		}

		SuperblockBookKeepingType* sbke = block_manager->Get_superblock_bookkeepings();
		if (block_manager->available_free_superblocks < block_pool_gc_hard_threshold) {
			/* 1. Pick candidate superblock. */
			SuperblockBookKeepingType* gc_candidate_sbke = nullptr;
			std::vector<std::pair<unsigned int, std::string>> skips;
			for (unsigned int candidate_id = 0; candidate_id < block_no_per_plane; candidate_id++) {
				if (sbke[candidate_id].Free_pages_count > 0 || sbke[candidate_id].Is_having_ongoing_gc() || sbke[candidate_id].Is_having_ongoing_program()) {
					std::string reason;
					if (sbke[candidate_id].Free_pages_count > 0) {
						reason = "Free pages";
					} else if (sbke[candidate_id].Is_having_ongoing_gc()) {
						reason = "Ongoing GC";
					} else if (sbke[candidate_id].Is_having_ongoing_program()) {
						reason = "Ongoing Program";
					}
					skips.push_back({candidate_id, reason});
					continue;
				}
				if (gc_candidate_sbke == nullptr || gc_candidate_sbke->Invalid_pages_count < sbke[candidate_id].Invalid_pages_count) {
					gc_candidate_sbke = &sbke[candidate_id];
				}
			}

			if (gc_candidate_sbke == nullptr) {
				PRINT_ERROR("No AVAILABLE GC Candidate SUPERBLOCK IN WARMUP.")
				return;
			}

			if (skips.size() > block_pool_gc_threshold + 1) {
				for (auto skip : skips) {
					PRINT_MESSAGE(skip.first << " " << skip.second << " PCount: " << sbke[skip.first].ongoing_program_transactions);
				}
				ERRO("Skipping multiple superblocks."); // current write block + reserved blocks
			}

			/* 2. Prepare erase transactions and submit. */

			/* Print skips. */
			// for (auto skip : skips) {
			// 	PRINT_MESSAGE(skip.first << " " << skip.second << " PCount: " << sbke[skip.first].ongoing_program_transactions);
			// }
			// std::cout << std::endl;

			/* 3. Reclaim blocks */
			unsigned long v_pages = 0, v_pages_before_gc = gc_candidate_sbke->Valid_pages_count;
			INFO("------------------\nVictim: " << gc_candidate_sbke->ID << ", VSubPages: " << v_pages_before_gc << ", Ratio: " << (double)v_pages_before_gc / gc_candidate_sbke->Total_pages_count * 100 << "%");
			unsigned long partial_valid_pages = 0, invalid_subpages_in_partial_valid_pages = 0, fullvalidpages = 0;
			if (v_pages_before_gc > 0)
			for (unsigned int page_id = 0; page_id < pages_no_per_block; page_id++) {
				for (unsigned int chnl_id = 0; chnl_id < channel_count; chnl_id++)
					for (unsigned int chip_id = 0; chip_id < chip_no_per_channel; chip_id++)
						for (unsigned int die_id = 0; die_id < die_no_per_chip; die_id++)
							for (unsigned int pl_id = 0; pl_id < plane_no_per_die; pl_id++)  {
								int vsubpages = 0; // valid subpages
								for (unsigned int subpage_id = 0; subpage_id < Device_Parameter_Set::SubpagesPerPage; subpage_id++) {
									if (block_manager->Is_subpage_valid(gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id], page_id * Device_Parameter_Set::SubpagesPerPage + subpage_id)) {
										vsubpages++;
										NVM::FlashMemory::Physical_Page_Address gc_candidate_address(chnl_id, chip_id, die_id, pl_id, gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id]->BlockID, page_id, subpage_id);
										NVM::FlashMemory::Physical_Page_Address newaddr;

										auto meta = flash_controller->Get_metadata(gc_candidate_address);
										assert(meta.LPA != NO_LPA && meta.LPA != PARITY_LPA);

										v_pages++;

										block_manager->Invalidate_page_in_block(gc_candidate_sbke->Stream_id, gc_candidate_address);
										block_manager->Allocate_Page_To_Warmup(gc_candidate_sbke->Stream_id, newaddr);
										address_mapping_unit->Get_nvm_controller()->Set_metadata(newaddr, {meta.LPA, 0});
										domains[gc_candidate_sbke->Stream_id]->Update_mapping_info_for_fill_device(address_mapping_unit->Is_ideal_mapping_table(), gc_candidate_sbke->Stream_id, meta.LPA, address_mapping_unit->Convert_address_to_ppa(newaddr), (1ULL << sector_no_per_subpage) - 1);
										address_mapping_unit->trick_for_MPWB(newaddr);
										if (address_mapping_unit->get_ftl()->Is_Last_Data_Page_In_RAIN_Group(newaddr)) {
											while (block_manager->parities.size()) {
												auto parity_addr = block_manager->parities.front();
												block_manager->parities.pop_front();
												address_mapping_unit->Get_nvm_controller()->Set_metadata(parity_addr, {PARITY_LPA, 0});
												address_mapping_unit->trick_for_MPWB(parity_addr);
											}
										}
									}
								}
								if (vsubpages > 0 && vsubpages < Device_Parameter_Set::SubpagesPerPage) {
									partial_valid_pages++;
									invalid_subpages_in_partial_valid_pages += Device_Parameter_Set::SubpagesPerPage - vsubpages;
								} else if (vsubpages == Device_Parameter_Set::SubpagesPerPage) {
									fullvalidpages++;
								}
							}
			}

			if (__glibc_unlikely(v_pages != v_pages_before_gc)) {
				ERRO("[WARMUP] GC: Superblock " << gc_candidate_sbke->ID << " vPages " << v_pages << " " << v_pages_before_gc << " ivPages " << gc_candidate_sbke->Invalid_pages_count << " Free blocks " << block_manager->available_free_superblocks);
				PRINT_ERROR("GC: Superblock " << gc_candidate_sbke->ID << " vPages " << v_pages << " " << v_pages_before_gc << " ivPages " << gc_candidate_sbke->Invalid_pages_count << " Free blocks " << block_manager->available_free_superblocks);
			}

			/* 4. Submit erase transactions and schedule. */
			/* Erase transactions will be submitted until all page_movement_activities finishes. */
			/* If no page_movement_activities, submit erase transactions immediately. */
			block_manager->Add_Erased_Block_To_Pool_In_Warmup(gc_candidate_sbke);
		}
	}
	void GC_and_WL_Unit_Page_Level::DoGC_To_Warmup_Copyback(SSD_Components::AddressMappingDomain ** domains)
	{
		if (allocation_mode != Address_Allocation_Mode::SUPERBLOCK_LEVEL)
			ERRO("The GC unit is not working in superblock allocation mode!");

		if (Get_ongoing_reclaiming_blocks() >= MAX_ONGOING_SUPERBLOCKS_IN_RECLAIM) {
			return;
		}

		if (block_manager->available_free_superblocks >= block_pool_gc_hard_threshold) {
			return;
		}

		SuperblockBookKeepingType* sbke = block_manager->Get_superblock_bookkeepings();
		SuperblockBookKeepingType* gc_candidate_sbke = nullptr;
		std::vector<std::pair<unsigned int, std::string>> skips;
		for (unsigned int candidate_id = 0; candidate_id < block_no_per_plane; candidate_id++) {
			if (sbke[candidate_id].Free_pages_count > 0 || sbke[candidate_id].Is_having_ongoing_gc() || sbke[candidate_id].Is_having_ongoing_program()) {
				std::string reason;
				if (sbke[candidate_id].Free_pages_count > 0) {
					reason = "Free pages";
				} else if (sbke[candidate_id].Is_having_ongoing_gc()) {
					reason = "Ongoing GC";
				} else if (sbke[candidate_id].Is_having_ongoing_program()) {
					reason = "Ongoing Program";
				}
				skips.push_back({candidate_id, reason});
				continue;
			}
			if (gc_candidate_sbke == nullptr || gc_candidate_sbke->Invalid_pages_count < sbke[candidate_id].Invalid_pages_count) {
				gc_candidate_sbke = &sbke[candidate_id];
			}
		}

		INFO("------------------\nVictim: " << gc_candidate_sbke->ID << ", VSubPages: " << gc_candidate_sbke->Valid_pages_count << ", Ratio: " << (double)gc_candidate_sbke->Valid_pages_count / gc_candidate_sbke->Total_pages_count * 100 << "%");

		mrow_copyback_gc_attrs->num_gc_superpages = gc_candidate_sbke->Valid_pages_count / (channel_count * chip_no_per_channel * die_no_per_chip * plane_no_per_die * Device_Parameter_Set::SubpagesPerPage);
		mrow_copyback_gc_attrs->gc_candidate_sbke = gc_candidate_sbke;

		// list of page addresses containing different number of valid subpages.
		auto slots = mrow_copyback_gc_attrs->slots;
		memset(mrow_copyback_gc_attrs->cant_chip_use_mrow_copyback, 0, sizeof(mrow_copyback_gc_attrs->cant_chip_use_mrow_copyback));
		memset(mrow_copyback_gc_attrs->plane_copyback_writes_counter, 0, sizeof(mrow_copyback_gc_attrs->plane_copyback_writes_counter));
		memset(mrow_copyback_gc_attrs->is_gc_erase_submitted, 0, sizeof(mrow_copyback_gc_attrs->is_gc_erase_submitted));

		if (gc_candidate_sbke->Valid_pages_count > 0) {
			for (unsigned int chnl_id = 0; chnl_id < channel_count; chnl_id++) {
				for (unsigned int chip_id = 0; chip_id < chip_no_per_channel; chip_id++) {
					for (unsigned int die_id = 0; die_id < die_no_per_chip; die_id++) {
						for (unsigned int pl_id = 0; pl_id < plane_no_per_die; pl_id++)  {
							for (unsigned int v = 0; v < (1ULL << Device_Parameter_Set::SubpagesPerPage); v++) {
								slots[chnl_id][chip_id][die_id][pl_id][v].clear();
							}
							for (unsigned int page_id = 0; page_id < pages_no_per_block; page_id++) {
								uint8_t v = 0; // bitmap for feasible copybacks.
								uint8_t page_vbits = 0; // bitmap for subpage valid bits.
								for (unsigned int subpage_id = 0; subpage_id < Device_Parameter_Set::SubpagesPerPage; subpage_id++) {
									auto &block = gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id];
									bool subpg_valid = block_manager->Is_subpage_valid(block, page_id * Device_Parameter_Set::SubpagesPerPage + subpage_id);
									bool exceed_copyback_threshold = flash_controller->Get_metadata({chnl_id, chip_id, die_id, pl_id, block->BlockID, page_id, subpage_id}).copyback_times < Device_Parameter_Set::copyback_threshold;
									if (subpg_valid && exceed_copyback_threshold) {
										v |= 1 << subpage_id;
									}
									if (subpg_valid) {
										page_vbits |= 1 << subpage_id;
									}
								}

								if (page_vbits == 0) continue;

								// Only record page addresses instead of subpage addresses.
								slots[chnl_id][chip_id][die_id][pl_id][v].push_back(std::make_pair(NVM::FlashMemory::Physical_Page_Address(chnl_id, chip_id, die_id, pl_id, gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id]->BlockID, page_id, 0), page_vbits));
							}
						}
					}
				}
			}
		}

		std::list<NVM::FlashMemory::Physical_Page_Address> readout_addresses;

		for (int chnl_id = 0; chnl_id < channel_count; chnl_id++) {
			for (int chip_id = 0; chip_id < chip_no_per_channel; chip_id++) {
				for (int die_id = 0; die_id < die_no_per_chip; die_id++) {
					while (mrow_copyback_gc_attrs->cant_chip_use_mrow_copyback[chnl_id][chip_id][die_id] == false) {
						std::vector<std::pair<int, int>> legal_match;
						bool cando_copyback = Can_Do_Copyback(legal_match, NVM::FlashMemory::Physical_Page_Address(chnl_id, chip_id, die_id, 0, 0, 0, 0));
						if (!cando_copyback) break;

						// Start issuing copyback transactions.
						std::list<NVM_Transaction_Flash_Copyback_WR*> mrow_ops_a, mrow_ops_b;
						int n_rout = 0;
						for (int pl_id = 0; pl_id < plane_no_per_die; pl_id++) {
							int a = legal_match[pl_id].first, b = legal_match[pl_id].second;
							NVM::FlashMemory::Physical_Page_Address addr_a;
							int a_pagev = 0;
							if (a) {
								addr_a = slots[chnl_id][chip_id][die_id][pl_id][a].front().first;
								a_pagev = slots[chnl_id][chip_id][die_id][pl_id][a].front().second;
								slots[chnl_id][chip_id][die_id][pl_id][a].pop_front();
							}
							auto addr_b = slots[chnl_id][chip_id][die_id][pl_id][b].front().first;
							int b_pagev = slots[chnl_id][chip_id][die_id][pl_id][b].front().second;
							assert(b_pagev == b); // if this is a two-read-one-write/full write, the second read's page valid bitmap must be equal to copyback bitmap.
							slots[chnl_id][chip_id][die_id][pl_id][b].pop_front();

							// bit 1 indicates there is a conflict on this slot. This subpage of first read should be transferred out.
							int spill_bits = (a_pagev + b_pagev) - 0b1111;
							for (int subpage_id = 0; subpage_id < Device_Parameter_Set::SubpagesPerPage; subpage_id++) {
								if (a == 0) break;
								addr_a.SubpageID = subpage_id;
								if (a /* a must be not 0b0000 */ && block_manager->Is_subpage_valid(gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id], addr_a.PageID * Device_Parameter_Set::SubpagesPerPage + subpage_id)) {
									if (spill_bits & (1ULL << subpage_id)) {
										// ta->readout = true;
										readout_addresses.push_back(addr_a);
										n_rout++;
									} else {
										block_manager->Invalidate_page_in_block(gc_candidate_sbke->Stream_id, addr_a);
										auto meta = flash_controller->Get_metadata(addr_a);
										meta.copyback_times = meta.copyback_times + 1;
										auto newaddr = addr_a;
										block_manager->Allocate_Page_To_Warmup_Copyback(gc_candidate_sbke->Stream_id, newaddr);
										flash_controller->Set_metadata(newaddr, meta);
										domains[gc_candidate_sbke->Stream_id]->Update_mapping_info_for_fill_device(address_mapping_unit->Is_ideal_mapping_table(), gc_candidate_sbke->Stream_id, meta.LPA, address_mapping_unit->Convert_address_to_ppa(newaddr), (1ULL << sector_no_per_subpage) - 1);
										address_mapping_unit->trick_for_MPWB(newaddr);

										if (address_mapping_unit->get_ftl()->Is_Last_Data_Page_In_RAIN_Group(newaddr)) {
											while (block_manager->parities.size()) {
												auto parity_addr = block_manager->parities.front();
												block_manager->parities.pop_front();
												address_mapping_unit->Get_nvm_controller()->Set_metadata(parity_addr, {PARITY_LPA, 0});
												address_mapping_unit->trick_for_MPWB(parity_addr);
											}
										}
									}
								}
							}

							for (int subpage_id = 0; subpage_id < Device_Parameter_Set::SubpagesPerPage; subpage_id++) {
								addr_b.SubpageID = subpage_id;
								if (block_manager->Is_subpage_valid(gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id], addr_b.PageID * Device_Parameter_Set::SubpagesPerPage + subpage_id)) {
									block_manager->Invalidate_page_in_block(gc_candidate_sbke->Stream_id, addr_b);
									auto meta = flash_controller->Get_metadata(addr_b);
									meta.copyback_times = meta.copyback_times + 1;
									auto newaddr = addr_b;
									block_manager->Allocate_Page_To_Warmup_Copyback(gc_candidate_sbke->Stream_id, newaddr);
									flash_controller->Set_metadata(newaddr, meta);
									domains[gc_candidate_sbke->Stream_id]->Update_mapping_info_for_fill_device(address_mapping_unit->Is_ideal_mapping_table(), gc_candidate_sbke->Stream_id, meta.LPA, address_mapping_unit->Convert_address_to_ppa(newaddr), (1ULL << sector_no_per_subpage) - 1);
									address_mapping_unit->trick_for_MPWB(newaddr);

									if (address_mapping_unit->get_ftl()->Is_Last_Data_Page_In_RAIN_Group(newaddr)) {
										while (block_manager->parities.size()) {
											auto parity_addr = block_manager->parities.front();
											block_manager->parities.pop_front();
											address_mapping_unit->Get_nvm_controller()->Set_metadata(parity_addr, {PARITY_LPA, 0});
											address_mapping_unit->trick_for_MPWB(parity_addr);
										}
									}
								}
							}
						}
					}
				}
			}
		}
		for (int chnl_id = 0; chnl_id < channel_count; chnl_id++) {
			for (int chip_id = 0; chip_id < chip_no_per_channel; chip_id++) {
				for (int die_id = 0; die_id < die_no_per_chip; die_id++) {
					for (int pl_id = 0; pl_id < plane_no_per_die; pl_id++) {
						for (int v = 0; v < (1ULL << Device_Parameter_Set::SubpagesPerPage); v++) {
							while (slots[chnl_id][chip_id][die_id][pl_id][v].size()) {
								auto gc_addr = slots[chnl_id][chip_id][die_id][pl_id][v].front().first;
								slots[chnl_id][chip_id][die_id][pl_id][v].pop_front();
								for (unsigned int subpage_id = 0; subpage_id < Device_Parameter_Set::SubpagesPerPage; subpage_id++) {
									if (block_manager->Is_subpage_valid(gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id], gc_addr.PageID * Device_Parameter_Set::SubpagesPerPage + subpage_id)) {
										NVM::FlashMemory::Physical_Page_Address gc_candidate_address(chnl_id, chip_id, die_id, pl_id, gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id]->BlockID, gc_addr.PageID, subpage_id);
										NVM::FlashMemory::Physical_Page_Address newaddr;

										auto meta = flash_controller->Get_metadata(gc_candidate_address);
										assert(meta.LPA != NO_LPA && meta.LPA != PARITY_LPA);

										block_manager->Invalidate_page_in_block(gc_candidate_sbke->Stream_id, gc_candidate_address);
										block_manager->Allocate_Page_To_Warmup(gc_candidate_sbke->Stream_id, newaddr);
										address_mapping_unit->Get_nvm_controller()->Set_metadata(newaddr, {meta.LPA, 0});
										domains[gc_candidate_sbke->Stream_id]->Update_mapping_info_for_fill_device(address_mapping_unit->Is_ideal_mapping_table(), gc_candidate_sbke->Stream_id, meta.LPA, address_mapping_unit->Convert_address_to_ppa(newaddr), (1ULL << sector_no_per_subpage) - 1);
										address_mapping_unit->trick_for_MPWB(newaddr);
										if (address_mapping_unit->get_ftl()->Is_Last_Data_Page_In_RAIN_Group(newaddr)) {
											while (block_manager->parities.size()) {
												auto parity_addr = block_manager->parities.front();
												block_manager->parities.pop_front();
												address_mapping_unit->Get_nvm_controller()->Set_metadata(parity_addr, {PARITY_LPA, 0});
												address_mapping_unit->trick_for_MPWB(parity_addr);
											}
										}
									}
								}
							}
						}
					}
				}
			}
		}
		while (readout_addresses.size()) {
			auto gc_candidate_address = readout_addresses.front();
			readout_addresses.pop_front();
			NVM::FlashMemory::Physical_Page_Address newaddr;

			auto meta = flash_controller->Get_metadata(gc_candidate_address);
			assert(meta.LPA != NO_LPA && meta.LPA != PARITY_LPA);

			block_manager->Invalidate_page_in_block(gc_candidate_sbke->Stream_id, gc_candidate_address);
			block_manager->Allocate_Page_To_Warmup(gc_candidate_sbke->Stream_id, newaddr);
			address_mapping_unit->Get_nvm_controller()->Set_metadata(newaddr, {meta.LPA, 0});
			domains[gc_candidate_sbke->Stream_id]->Update_mapping_info_for_fill_device(address_mapping_unit->Is_ideal_mapping_table(), gc_candidate_sbke->Stream_id, meta.LPA, address_mapping_unit->Convert_address_to_ppa(newaddr), (1ULL << sector_no_per_subpage) - 1);
			address_mapping_unit->trick_for_MPWB(newaddr);
			if (address_mapping_unit->get_ftl()->Is_Last_Data_Page_In_RAIN_Group(newaddr)) {
				while (block_manager->parities.size()) {
					auto parity_addr = block_manager->parities.front();
					block_manager->parities.pop_front();
					address_mapping_unit->Get_nvm_controller()->Set_metadata(parity_addr, {PARITY_LPA, 0});
					address_mapping_unit->trick_for_MPWB(parity_addr);
				}
			}
		}
		block_manager->Add_Erased_Block_To_Pool_In_Warmup(gc_candidate_sbke);
	}
	/* Superblock-based page-level GC. */
	void GC_and_WL_Unit_Page_Level::Superblock_Check_GC_Required()
	{
		if (use_copyback) {
			// Superblock_Check_Copyback_GC_Required();
			// return;

			if (Get_ongoing_reclaiming_blocks() >= MAX_ONGOING_SUPERBLOCKS_IN_RECLAIM) {
				return;
			}
			if (block_manager->available_free_superblocks >= block_pool_gc_hard_threshold) {
				return;
			}

			SuperblockBookKeepingType* sbke = block_manager->Get_superblock_bookkeepings();
			SuperblockBookKeepingType* gc_candidate_sbke = nullptr;
			std::vector<std::pair<unsigned int, std::string>> skips;
			for (unsigned int candidate_id = 0; candidate_id < block_no_per_plane; candidate_id++) {
				if (sbke[candidate_id].Free_pages_count > 0 || sbke[candidate_id].Is_having_ongoing_gc() || sbke[candidate_id].Is_having_ongoing_program()) {
					std::string reason;
					if (sbke[candidate_id].Free_pages_count > 0) {
						reason = "Free pages";
					} else if (sbke[candidate_id].Is_having_ongoing_gc()) {
						reason = "Ongoing GC";
					} else if (sbke[candidate_id].Is_having_ongoing_program()) {
						reason = "Ongoing Program";
					}
					skips.push_back({candidate_id, reason});
					continue;
				}
				if (gc_candidate_sbke == nullptr || gc_candidate_sbke->Invalid_pages_count < sbke[candidate_id].Invalid_pages_count) {
					gc_candidate_sbke = &sbke[candidate_id];
				}
			}

			// read metadata.
			gc_metadata_page_reads = channel_count * chip_no_per_channel * die_no_per_chip * plane_no_per_die;
			tsu->Prepare_for_transaction_submit();
			auto page_no_per_block = Device_Parameter_Set::Flash_Parameters.Page_No_Per_Block;
			auto nr_parity = page_no_per_block / block_manager->get_ftl()->RAIN_Stripe_Size();
			for (flash_channel_ID_type chnl = 0; chnl < channel_count; chnl++) {
				for (flash_chip_ID_type chip = 0; chip < chip_no_per_channel; chip++) {
					for (flash_die_ID_type die = 0; die < die_no_per_chip; die++) {
						for (flash_plane_ID_type plane = 0; plane < plane_no_per_die; plane++) {
							for (flash_subpage_ID_type subpage = Device_Parameter_Set::SubpagesPerPage - 1; subpage < Device_Parameter_Set::SubpagesPerPage; subpage++) {
								NVM::FlashMemory::Physical_Page_Address meta_addr = {chnl, chip, die, plane, gc_candidate_sbke->erase_blocks[chnl][chip][die][plane]->BlockID, page_no_per_block - nr_parity - 1, subpage};
								auto metadata_read = new NVM_Transaction_Flash_RD(Transaction_Source_Type::USERIO, gc_candidate_sbke->Stream_id, sector_no_per_subpage * SECTOR_SIZE_IN_BYTE, PARITY_LPA, address_mapping_unit->Convert_address_to_ppa(meta_addr), meta_addr, NULL, 0, NULL, 0, INVALID_TIME_STAMP);

								metadata_read->is_metadata_page = true;	
								tsu->Submit_transaction(metadata_read);
							}
						}
					}
				}
			}
			tsu->Schedule();
		} else {
			Superblock_Check_Normal_GC_Required();
		}
	}

	bool GC_and_WL_Unit_Page_Level::Can_Do_Copyback(std::vector<std::pair<int, int>> &res_match, NVM::FlashMemory::Physical_Page_Address addr)
	{
		int chnl_id = addr.ChannelID;
		int chip_id = addr.ChipID;
		int die_id = addr.DieID;
		int num_gc_superpages = mrow_copyback_gc_attrs->num_gc_superpages;
		int copyback_plane_bit[plane_no_per_die];
		std::pair<int, int> legal_match[plane_no_per_die];
		auto &slots = mrow_copyback_gc_attrs->slots;
		for (unsigned int pl_id = 0; pl_id < plane_no_per_die; pl_id++) {
			if (mrow_copyback_gc_attrs->plane_copyback_writes_counter[chnl_id][chip_id][die_id][pl_id] >= num_gc_superpages) {
				mrow_copyback_gc_attrs->cant_chip_use_mrow_copyback[chnl_id][chip_id][die_id] = 1;
				break;
			}
			copyback_plane_bit[pl_id] = 0;

			if (slots[chnl_id][chip_id][die_id][pl_id][0b1111].size() > 0) {
				// MROW: One read One Write
				copyback_plane_bit[pl_id] = 1;
				legal_match[pl_id] = {0b0000, 0b1111}; // no first read, for compactibility with a + b - 0b1111
			} else {
				for (int a = 1; a < (1ULL << Device_Parameter_Set::SubpagesPerPage) - 1; a++) { // except 0b0000 and 0b1111
					for (int b : mrow_table[a]) {
						if (mrow_copyback_gc_attrs->slots[chnl_id][chip_id][die_id][pl_id][a].size() > 0 && mrow_copyback_gc_attrs->slots[chnl_id][chip_id][die_id][pl_id][b].size() > 0) {
							// Make sure page valid bitmap is equal to copyback bitmap. This is for such a case:
							// page vbits: (a)1110, (b)1111
							// copyback vbits: (a)1110, (b)1101
							// then the third subpage of b must be transferred out since it copyback counts exceed the threshold. But the third page of a can do copyback. 
							int n = mrow_copyback_gc_attrs->slots[chnl_id][chip_id][die_id][pl_id][b].size();
							bool eq = false;
							while (n--) {
								eq = mrow_copyback_gc_attrs->slots[chnl_id][chip_id][die_id][pl_id][b].front().second == b;
								if (eq) {
									copyback_plane_bit[pl_id] = 1;
									legal_match[pl_id] = {a, b};
									break;
								} else {
									// replace front because we fetch items from front.
									mrow_copyback_gc_attrs->slots[chnl_id][chip_id][die_id][pl_id][b].push_back(mrow_copyback_gc_attrs->slots[chnl_id][chip_id][die_id][pl_id][b].front());
									mrow_copyback_gc_attrs->slots[chnl_id][chip_id][die_id][pl_id][b].pop_front();
								}
							}
							if (eq) break;
						}
					}
					if (copyback_plane_bit[pl_id] == 1) {
						break;
					}
				}
			}

			if (copyback_plane_bit[pl_id] == 0) {
				mrow_copyback_gc_attrs->cant_chip_use_mrow_copyback[chnl_id][chip_id][die_id] = 1;
				break;
			}

			mrow_copyback_gc_attrs->plane_copyback_writes_counter[chnl_id][chip_id][die_id][pl_id]++;
		}
		if (mrow_copyback_gc_attrs->cant_chip_use_mrow_copyback[chnl_id][chip_id][die_id] == 0) {
			res_match.clear();
			for (int p = 0; p < plane_no_per_die; p++) {
				if (copyback_plane_bit[p] == 1) {
					res_match.push_back(legal_match[p]);
				}
			}
		}

		return mrow_copyback_gc_attrs->cant_chip_use_mrow_copyback[chnl_id][chip_id][die_id] == 0;
	}

	void GC_and_WL_Unit_Page_Level::Superblock_Check_Copyback_GC_Required()
	{
		if (allocation_mode != Address_Allocation_Mode::SUPERBLOCK_LEVEL) {
			PRINT_ERROR("The GC unit is working in static allocation mode!")
		}

		if (Get_ongoing_reclaiming_blocks() >= MAX_ONGOING_SUPERBLOCKS_IN_RECLAIM) {
			return;
		}

		SuperblockBookKeepingType* sbke = block_manager->Get_superblock_bookkeepings();
		if (block_manager->available_free_superblocks <= block_pool_gc_threshold) {
			/* 1. Pick candidate superblock. */
			SuperblockBookKeepingType* gc_candidate_sbke = nullptr;
			std::vector<std::pair<unsigned int, std::string>> skips;
			for (unsigned int candidate_id = 0; candidate_id < block_no_per_plane; candidate_id++) {
				if (sbke[candidate_id].Free_pages_count > 0 || sbke[candidate_id].Is_having_ongoing_gc() || sbke[candidate_id].Is_having_ongoing_program()) {
					std::string reason;
					if (sbke[candidate_id].Free_pages_count > 0) {
						reason = "Free pages";
					} else if (sbke[candidate_id].Is_having_ongoing_gc()) {
						reason = "Ongoing GC";
					} else if (sbke[candidate_id].Is_having_ongoing_program()) {
						reason = "Ongoing Program";
					}
					skips.push_back({candidate_id, reason});
					continue;
				}
				if (gc_candidate_sbke == nullptr || gc_candidate_sbke->Invalid_pages_count < sbke[candidate_id].Invalid_pages_count) {
					gc_candidate_sbke = &sbke[candidate_id];
				}
			}

			if (gc_candidate_sbke == nullptr) {
				PRINT_ERROR("No AVAILABLE GC Candidate SUPERBLOCK.")
				return;
			}

			/* 2. Prepare erase transactions and submit. */
			Stats::Total_gc_executions++;
			tsu->Prepare_for_transaction_submit();

			Increment_ongoing_reclaiming_blocks(gc_candidate_sbke->ID);
			gc_candidate_sbke->ongoing_erase_transactions = channel_count * chip_no_per_channel * die_no_per_chip * plane_no_per_die;

			auto gc_erase_trs = mrow_copyback_gc_attrs->gc_erase_trs;
			for (unsigned int chnl_id = 0; chnl_id < channel_count; chnl_id++)
				for (unsigned int chip_id = 0; chip_id < chip_no_per_channel; chip_id++)
					for (unsigned int die_id = 0; die_id < die_no_per_chip; die_id++)
						for (unsigned int pl_id = 0; pl_id < plane_no_per_die; pl_id++) {
							NVM::FlashMemory::Physical_Page_Address gc_candidate_address(chnl_id, chip_id, die_id, pl_id, gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id]->BlockID, 0);
							gc_erase_trs[chnl_id][chip_id][die_id][pl_id] = new NVM_Transaction_Flash_ER(Transaction_Source_Type::GC_WL, gc_candidate_sbke->Stream_id, gc_candidate_address);
							gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id]->Erase_transaction = gc_erase_trs[chnl_id][chip_id][die_id][pl_id];
							block_manager->GC_WL_started(gc_candidate_address);
							block_manager->Get_plane_bookkeeping_entry(gc_candidate_address)->Ongoing_erase_operations.insert(gc_candidate_address.BlockID);
							address_mapping_unit->Set_barrier_for_accessing_physical_block(gc_candidate_address);
						}

			/* 3. Reclaim blocks */
			unsigned long partial_valid_pages = 0, invalid_subpages_in_partial_valid_pages = 0, fullvalidpages = 0;
			INFO("------------------\nVictim: " << gc_candidate_sbke->ID << ", VSubPages: " << gc_candidate_sbke->Valid_pages_count << ", Ratio: " << (double)gc_candidate_sbke->Valid_pages_count / gc_candidate_sbke->Total_pages_count * 100 << "%");

			if (gc_candidate_sbke->Valid_pages_count == 0) {
				std::cout << "GC: Superblock " << gc_candidate_sbke->ID << " vPages " << gc_candidate_sbke->Valid_pages_count << " ivPages " << gc_candidate_sbke->Invalid_pages_count << " Free blocks " << block_manager->available_free_superblocks << std::endl;
			}

			// TODO: First, we need to use normal gc to make superblock's erase blocks have identical write points (or just skip them).

			mrow_copyback_gc_attrs->num_gc_superpages = gc_candidate_sbke->Valid_pages_count / (channel_count * chip_no_per_channel * die_no_per_chip * plane_no_per_die * Device_Parameter_Set::SubpagesPerPage);
			mrow_copyback_gc_attrs->gc_candidate_sbke = gc_candidate_sbke;

			// list of page addresses containing different number of valid subpages.
			auto slots = mrow_copyback_gc_attrs->slots;
			memset(mrow_copyback_gc_attrs->cant_chip_use_mrow_copyback, 0, sizeof(mrow_copyback_gc_attrs->cant_chip_use_mrow_copyback));
			memset(mrow_copyback_gc_attrs->plane_copyback_writes_counter, 0, sizeof(mrow_copyback_gc_attrs->plane_copyback_writes_counter));
			memset(mrow_copyback_gc_attrs->is_gc_erase_submitted, 0, sizeof(mrow_copyback_gc_attrs->is_gc_erase_submitted));

			if (gc_candidate_sbke->Valid_pages_count > 0) {
				for (unsigned int chnl_id = 0; chnl_id < channel_count; chnl_id++) {
					for (unsigned int chip_id = 0; chip_id < chip_no_per_channel; chip_id++) {
						for (unsigned int die_id = 0; die_id < die_no_per_chip; die_id++) {
							for (unsigned int pl_id = 0; pl_id < plane_no_per_die; pl_id++)  {
								for (unsigned int v = 0; v < (1ULL << Device_Parameter_Set::SubpagesPerPage); v++) {
									slots[chnl_id][chip_id][die_id][pl_id][v].clear();
								}
								for (unsigned int page_id = 0; page_id < pages_no_per_block; page_id++) {
									uint8_t v = 0; // bitmap for feasible copybacks.
									uint8_t page_vbits = 0; // bitmap for subpage valid bits.
									for (unsigned int subpage_id = 0; subpage_id < Device_Parameter_Set::SubpagesPerPage; subpage_id++) {
										auto &block = gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id];
										bool subpg_valid = block_manager->Is_subpage_valid(block, page_id * Device_Parameter_Set::SubpagesPerPage + subpage_id);
										bool exceed_copyback_threshold = flash_controller->Get_metadata({chnl_id, chip_id, die_id, pl_id, block->BlockID, page_id, subpage_id}).copyback_times < Device_Parameter_Set::copyback_threshold;
										if (subpg_valid && exceed_copyback_threshold) {
											v |= 1 << subpage_id;
										}
										if (subpg_valid) {
											gc_erase_trs[chnl_id][chip_id][die_id][pl_id]->page_movements++;
											page_vbits |= 1 << subpage_id;
										}
									}

									if (page_vbits == 0) continue;

									// Only record page addresses instead of subpage addresses.
									slots[chnl_id][chip_id][die_id][pl_id][v].push_back(std::make_pair(NVM::FlashMemory::Physical_Page_Address(chnl_id, chip_id, die_id, pl_id, gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id]->BlockID, page_id, 0), page_vbits));
								}
							}
						}
					}
				}
			}

			for (int chnl_id = 0; chnl_id < channel_count; chnl_id++) {
				for (int chip_id = 0; chip_id < chip_no_per_channel; chip_id++) {
					for (int die_id = 0; die_id < die_no_per_chip; die_id++) {
						NVM::FlashMemory::Physical_Page_Address addr(chnl_id, chip_id, die_id, 0, gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][0]->BlockID, 0, 0);
						NVM_Transaction_Flash_Copyback_WR sample(Transaction_Source_Type::GC_WL, gc_candidate_sbke->Stream_id, sector_no_per_subpage * SECTOR_SIZE_IN_BYTE, flash_controller->Get_metadata(addr), NO_PPA, addr, NULL, 0, nullptr, ((1ULL << sector_no_per_subpage) - 1), INVALID_TIME_STAMP);
						MROW_Copyback_GC_Impl(&sample, true);
					}
				}
			}

			/* 
			 * Design:
			 * 1. Conflict: move page to DRAM
			 * 2. Hole: move page from DRAM
			 * 3. Termination Condition: 
			 * 		if a plane can not find enough subpages to form a full super-page, the copyback mode rolls back to normal mode.
			 */

			if (gc_candidate_sbke->Valid_pages_count == 0) {
				for (unsigned int chnl_id = 0; chnl_id < channel_count; chnl_id++)
				for (unsigned int chip_id = 0; chip_id < chip_no_per_channel; chip_id++)
					for (unsigned int die_id = 0; die_id < die_no_per_chip; die_id++)
						for (unsigned int pl_id = 0; pl_id < plane_no_per_die; pl_id++) {
							gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id]->Erase_transaction = gc_erase_trs[chnl_id][chip_id][die_id][pl_id];
							if (gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id]->Erase_transaction->page_movements == 0) {
								tsu->Submit_transaction(gc_erase_trs[chnl_id][chip_id][die_id][pl_id]);
							}
						}
			}

			tsu->Schedule();
		}
	}

	inline static int numof1(int n) {
		int count = 0;
		while (n) {
			count += n & 1;
			n >>= 1;
		}
		return count;
	}

	void GC_and_WL_Unit_Page_Level::MROW_Copyback_GC_Impl(NVM_Transaction_Flash* transaction, bool trigger_gc) {
		// TODO: We must find a pair of reads that are complementary or can fill an entire page (spilling pages are transferred to pages) for each plane.
		// If we cannot find such a pair, or generated lines exceed the superpages limit, GC rolls back to normal mode.
		// Case (1) full valid. (0x1111)
		// Case (2) 3 valid + 1 valid (0x1110, 0x1101, 0x1011, 0x0111)
		// Case (2) 2 valid + 2 valid (0x1100, 0x1010, 0x1001, 0x0110, 0x0101, 0x0011)

		int copyback_plane_bit[plane_no_per_die];
		int chnl_id = transaction->Address.ChannelID, chip_id = transaction->Address.ChipID, die_id = transaction->Address.DieID;
		std::pair<int, int> legal_match[plane_no_per_die];
		auto &slots = mrow_copyback_gc_attrs->slots;
		auto &gc_candidate_sbke = mrow_copyback_gc_attrs->gc_candidate_sbke;
		auto &gc_erase_trs = mrow_copyback_gc_attrs->gc_erase_trs;
		auto &num_gc_superpages = mrow_copyback_gc_attrs->num_gc_superpages;
		auto &mrow_readout_transactions = mrow_copyback_gc_attrs->mrow_readout_transactions;

		tsu->Prepare_for_transaction_submit();

		if (trigger_gc == false) {
			if (static_cast<NVM_Transaction_Flash_WR*>(transaction)->ExecutionMode == WriteExecutionModeType::COPYBACK) {
				auto tx = static_cast<NVM_Transaction_Flash_Copyback_WR*>(transaction);
				if (allocation_mode != Address_Allocation_Mode::SUPERBLOCK_LEVEL) {
					ERRO("Copyback is not supported unless its superblock-based FTL.");
				}
				if (tx->readout) {
					mrow_readout_transactions[chnl_id][chip_id][die_id][tx->Address.PlaneID].push_back(std::make_pair(tx->LPA, tx->Address));
				} else {
					block_manager->Program_transaction_serviced(transaction->Address);
					address_mapping_unit->Remove_barrier_for_accessing_lpa(transaction->Stream_id, transaction->LPA);

					auto erase_tr = tx->RelatedErase;
					erase_tr->page_movements--;

					assert(mrow_copyback_gc_attrs->is_gc_erase_submitted[erase_tr->Address.ChannelID][erase_tr->Address.ChipID][erase_tr->Address.DieID][erase_tr->Address.PlaneID] == false);

					if (erase_tr->page_movements == 0) {
						tsu->Submit_transaction(erase_tr);
						mrow_copyback_gc_attrs->is_gc_erase_submitted[erase_tr->Address.ChannelID][erase_tr->Address.ChipID][erase_tr->Address.DieID][erase_tr->Address.PlaneID] = true;
					}
				}
			} else {
				auto tx = static_cast<NVM_Transaction_Flash_WR*>(transaction);
				block_manager->Program_transaction_serviced(transaction->Address);
				address_mapping_unit->Remove_barrier_for_accessing_lpa(transaction->Stream_id, transaction->LPA);

				auto erase_tr = tx->RelatedErase;
				erase_tr->page_movements--;

				assert(mrow_copyback_gc_attrs->is_gc_erase_submitted[erase_tr->Address.ChannelID][erase_tr->Address.ChipID][erase_tr->Address.DieID][erase_tr->Address.PlaneID] == false);

				if (erase_tr->page_movements == 0) {
					tsu->Submit_transaction(erase_tr);
					mrow_copyback_gc_attrs->is_gc_erase_submitted[erase_tr->Address.ChannelID][erase_tr->Address.ChipID][erase_tr->Address.DieID][erase_tr->Address.PlaneID] = true;
				}
			}
		}

		for (unsigned int pl_id = 0; pl_id < plane_no_per_die; pl_id++) {
			if (mrow_copyback_gc_attrs->plane_copyback_writes_counter[chnl_id][chip_id][die_id][pl_id] >= num_gc_superpages) {
				mrow_copyback_gc_attrs->cant_chip_use_mrow_copyback[chnl_id][chip_id][die_id] = 1;
				break;
			}
			copyback_plane_bit[pl_id] = 0;
			if (slots[chnl_id][chip_id][die_id][pl_id][0b1111].size() > 0) {
				// MROW: One read One Write
				copyback_plane_bit[pl_id] = 1;
				legal_match[pl_id] = {0b0000, 0b1111}; // no first read, for compactibility with a + b - 0b1111
			} else {
				// MROW: Two read One Write
				for (int a = 1; a < (1ULL << Device_Parameter_Set::SubpagesPerPage) - 1; a++) { // except 0b0000 and 0b1111
					for (int b : mrow_table[a]) {
						if (mrow_copyback_gc_attrs->slots[chnl_id][chip_id][die_id][pl_id][a].size() > 0 && mrow_copyback_gc_attrs->slots[chnl_id][chip_id][die_id][pl_id][b].size() > 0) {
							// Make sure page valid bitmap is equal to copyback bitmap. This is for such a case:
							// page vbits: (a)1110, (b)1111
							// copyback vbits: (a)1110, (b)1101
							// then the third subpage of b must be transferred out since it copyback counts exceed the threshold. But the third page of a can do copyback. 
							int n = mrow_copyback_gc_attrs->slots[chnl_id][chip_id][die_id][pl_id][b].size();
							bool eq = false;
							while (n--) {
								eq = mrow_copyback_gc_attrs->slots[chnl_id][chip_id][die_id][pl_id][b].front().second == b;
								if (eq) {
									copyback_plane_bit[pl_id] = 1;
									legal_match[pl_id] = {a, b};
									break;
								} else {
									// replace front because we fetch items from front.
									mrow_copyback_gc_attrs->slots[chnl_id][chip_id][die_id][pl_id][b].push_back(mrow_copyback_gc_attrs->slots[chnl_id][chip_id][die_id][pl_id][b].front());
									mrow_copyback_gc_attrs->slots[chnl_id][chip_id][die_id][pl_id][b].pop_front();
								}
							}
							if (eq) break;
						}
					}
					if (copyback_plane_bit[pl_id] == 1) {
						break;
					}
				}
			}

			if (copyback_plane_bit[pl_id] == 0) {
				mrow_copyback_gc_attrs->cant_chip_use_mrow_copyback[chnl_id][chip_id][die_id] = 1;
				break;
			}

			mrow_copyback_gc_attrs->plane_copyback_writes_counter[chnl_id][chip_id][die_id][pl_id]++;
		}

		if (mrow_copyback_gc_attrs->cant_chip_use_mrow_copyback[chnl_id][chip_id][die_id] == 1) {
			// continue; // TODO: cannot use mrow copyback, rolls back to normal gc.
			for (int pl_id = 0; pl_id < plane_no_per_die; pl_id++) {
				NVM::FlashMemory::Physical_Page_Address addr;
				uint8_t page_vbits;
				// Check if there exist a valid page in the plane.
				{
					int v = 0;
					for (v = 0; v < (1ULL << Device_Parameter_Set::SubpagesPerPage); v++) {
						if (slots[chnl_id][chip_id][die_id][pl_id][v].size()) {
							addr = slots[chnl_id][chip_id][die_id][pl_id][v].front().first;
							page_vbits = slots[chnl_id][chip_id][die_id][pl_id][v].front().second;
							slots[chnl_id][chip_id][die_id][pl_id][v].pop_front();
							break;
						}
					}
					if (v == (1ULL << Device_Parameter_Set::SubpagesPerPage)) {
						// No valid page in the plane.
						if (mrow_readout_transactions[chnl_id][chip_id][die_id][pl_id].size() > 0) {
							auto pair = mrow_readout_transactions[chnl_id][chip_id][die_id][pl_id].front();
							mrow_readout_transactions[chnl_id][chip_id][die_id][pl_id].pop_front();
							auto reverse_lpa = pair.first;
							auto gc_candidate_addr = pair.second;

							assert(reverse_lpa != PARITY_LPA);
							// Since tx will be deleted (called from handle_transaction_serviced_from_PHY), we generate a new write transaction.
							auto gc_write = new NVM_Transaction_Flash_WR(Transaction_Source_Type::GC_WL, gc_candidate_sbke->Stream_id, sector_no_per_subpage * SECTOR_SIZE_IN_BYTE, reverse_lpa, NO_PPA, gc_candidate_addr, NULL, 0, nullptr, ((1ULL << sector_no_per_subpage) - 1), INVALID_TIME_STAMP);
							gc_write->ExecutionMode = WriteExecutionModeType::SIMPLE;
							gc_write->RelatedErase = gc_erase_trs[chnl_id][chip_id][die_id][pl_id];

							address_mapping_unit->Allocate_new_page_for_gc(gc_write, false);
							tsu->Submit_transaction(gc_write);
							assert(reverse_lpa != NO_LPA && reverse_lpa != PARITY_LPA);
						}
						continue;
					}
				}

				for (unsigned int subpage_id = 0; subpage_id < Device_Parameter_Set::SubpagesPerPage; subpage_id++) {
					if (block_manager->Is_subpage_valid(gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id], addr.PageID * Device_Parameter_Set::SubpagesPerPage + subpage_id)) {
						NVM::FlashMemory::Physical_Page_Address gc_candidate_address(chnl_id, chip_id, die_id, pl_id, gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id]->BlockID, addr.PageID, subpage_id);
						NVM_Transaction_Flash_RD* gc_read = NULL;
						NVM_Transaction_Flash_WR* gc_write = NULL;
						NVM_Transaction_Flash_ER* gc_erase_tr = gc_erase_trs[chnl_id][chip_id][die_id][pl_id];

						auto meta = flash_controller->Get_metadata(gc_candidate_address);
						LPA_type reverse_lpa = meta.LPA;
						assert(reverse_lpa != NO_LPA && reverse_lpa != PARITY_LPA);

						Stats::Total_page_movements_for_gc++;

						/* Cannot use copyback, so use normal gc instead. */
						gc_read = new NVM_Transaction_Flash_RD(Transaction_Source_Type::GC_WL, gc_candidate_sbke->Stream_id, sector_no_per_subpage * SECTOR_SIZE_IN_BYTE, reverse_lpa, address_mapping_unit->Convert_address_to_ppa(gc_candidate_address), gc_candidate_address, NULL, 0, NULL, 0, INVALID_TIME_STAMP);
						gc_write = new NVM_Transaction_Flash_WR(Transaction_Source_Type::GC_WL, gc_candidate_sbke->Stream_id, sector_no_per_subpage * SECTOR_SIZE_IN_BYTE, reverse_lpa, NO_PPA, gc_candidate_address, NULL, 0, gc_read, 0, INVALID_TIME_STAMP);
						gc_write->ExecutionMode = WriteExecutionModeType::SIMPLE;
						gc_write->RelatedErase = gc_erase_tr;
						gc_read->RelatedWrite = gc_write;
						tsu->Submit_transaction(gc_read);//Only the read transaction would be submitted. The Write transaction is submitted when the read transaction is finished and the LPA of the target page is determined
					}
				}
			}
		} else {
			NVM_Transaction_Flash_Copyback_WR *gc_tran = nullptr;
			std::list<NVM_Transaction_Flash_Copyback_WR*> mrow_ops_a, mrow_ops_b;
			int n_rout = 0;
			for (int pl_id = 0; pl_id < plane_no_per_die; pl_id++) {
				int a = legal_match[pl_id].first, b = legal_match[pl_id].second;
				NVM::FlashMemory::Physical_Page_Address addr_a;
				int a_pagev = 0;
				if (a) {
					addr_a = slots[chnl_id][chip_id][die_id][pl_id][a].front().first;
					a_pagev = slots[chnl_id][chip_id][die_id][pl_id][a].front().second;
					slots[chnl_id][chip_id][die_id][pl_id][a].pop_front();
				}
				auto addr_b = slots[chnl_id][chip_id][die_id][pl_id][b].front().first;
				int b_pagev = slots[chnl_id][chip_id][die_id][pl_id][b].front().second;
				assert(b_pagev == b); // if this is a two-read-one-write/full write, the second read's page valid bitmap must be equal to copyback bitmap.
				slots[chnl_id][chip_id][die_id][pl_id][b].pop_front();

				// bit 1 indicates there is a conflict on this slot. This subpage of first read should be transferred out.
				int spill_bits = (a_pagev + b_pagev) - 0b1111;
				for (int subpage_id = 0; subpage_id < Device_Parameter_Set::SubpagesPerPage; subpage_id++) {
					if (a == 0) break;
					addr_a.SubpageID = subpage_id;
					if (a /* a must be not 0b0000 */ && block_manager->Is_subpage_valid(gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id], addr_a.PageID * Device_Parameter_Set::SubpagesPerPage + subpage_id)) {
						auto ta = new NVM_Transaction_Flash_Copyback_WR(Transaction_Source_Type::GC_WL, gc_candidate_sbke->Stream_id, sector_no_per_subpage * SECTOR_SIZE_IN_BYTE, flash_controller->Get_metadata(addr_a), NO_PPA, addr_a, NULL, 0, nullptr, ((1ULL << sector_no_per_subpage) - 1), INVALID_TIME_STAMP);
						ta->ExecutionMode = WriteExecutionModeType::COPYBACK;
						ta->RelatedErase = gc_erase_trs[chnl_id][chip_id][die_id][pl_id];
						mrow_ops_a.push_back(ta);
						if (spill_bits & (1ULL << subpage_id)) {
							ta->readout = true;
							n_rout++;
						} else {
							address_mapping_unit->Allocate_new_page_for_gc(ta, false);
						}
						Stats::Total_page_movements_for_gc++;
					}
				}

				for (int subpage_id = 0; subpage_id < Device_Parameter_Set::SubpagesPerPage; subpage_id++) {
					addr_b.SubpageID = subpage_id;
					if (block_manager->Is_subpage_valid(gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id], addr_b.PageID * Device_Parameter_Set::SubpagesPerPage + subpage_id)) {
						auto tb = new NVM_Transaction_Flash_Copyback_WR(Transaction_Source_Type::GC_WL, gc_candidate_sbke->Stream_id, sector_no_per_subpage * SECTOR_SIZE_IN_BYTE, flash_controller->Get_metadata(addr_b), NO_PPA, addr_b, NULL, 0, nullptr, ((1ULL << sector_no_per_subpage) - 1), INVALID_TIME_STAMP);
						tb->ExecutionMode = WriteExecutionModeType::COPYBACK;
						tb->RelatedErase = gc_erase_trs[chnl_id][chip_id][die_id][pl_id];
						address_mapping_unit->Allocate_new_page_for_gc(tb, false);

						Stats::Total_page_movements_for_gc++;
						mrow_ops_b.push_back(tb);

						gc_tran = tb; // handle_transaction_serviced will delete transaction. So, we must keep the last transaction.
					}
				}
			}
			gc_tran->mrow_ops_a = mrow_ops_a;
			gc_tran->mrow_ops_b = mrow_ops_b;
			if (mrow_ops_a.size() == 0) gc_tran->reada_executed = true;
			assert(gc_tran->mrow_ops_a.size() + gc_tran->mrow_ops_b.size() - n_rout == plane_no_per_die * Device_Parameter_Set::SubpagesPerPage);

			tsu->Submit_transaction(gc_tran);
		}

		tsu->Schedule();
	}

	void GC_and_WL_Unit_Page_Level::Superblock_Check_Normal_GC_Required()
	{
		if (allocation_mode != Address_Allocation_Mode::SUPERBLOCK_LEVEL) {
			PRINT_ERROR("The GC unit is working in static allocation mode!")
		}

		if (Get_ongoing_reclaiming_blocks() >= MAX_ONGOING_SUPERBLOCKS_IN_RECLAIM) {
			return;
		}

		SuperblockBookKeepingType* sbke = block_manager->Get_superblock_bookkeepings();
		if (block_manager->available_free_superblocks <= block_pool_gc_threshold) {
			/* 1. Pick candidate superblock. */
			SuperblockBookKeepingType* gc_candidate_sbke = nullptr;
			std::vector<std::pair<unsigned int, std::string>> skips;
			for (unsigned int candidate_id = 0; candidate_id < block_no_per_plane; candidate_id++) {
				if (sbke[candidate_id].Free_pages_count > 0 || sbke[candidate_id].Is_having_ongoing_gc() || sbke[candidate_id].Is_having_ongoing_program()) {
					std::string reason;
					if (sbke[candidate_id].Free_pages_count > 0) {
						reason = "Free pages";
					} else if (sbke[candidate_id].Is_having_ongoing_gc()) {
						reason = "Ongoing GC";
					} else if (sbke[candidate_id].Is_having_ongoing_program()) {
						reason = "Ongoing Program";
					}
					skips.push_back({candidate_id, reason});
					continue;
				}
				if (gc_candidate_sbke == nullptr || gc_candidate_sbke->Invalid_pages_count < sbke[candidate_id].Invalid_pages_count) {
					gc_candidate_sbke = &sbke[candidate_id];
				}
			}

			if (gc_candidate_sbke == nullptr) {
				PRINT_ERROR("No AVAILABLE GC Candidate SUPERBLOCK.")
				return;
			}

			/* 2. Prepare erase transactions and submit. */
			Stats::Total_gc_executions++;
			tsu->Prepare_for_transaction_submit();

			unsigned int subpages_no_per_block = pages_no_per_block * Device_Parameter_Set::SubpagesPerPage;
			unsigned int max_valid_pages = 0, min_valid_pages = subpages_no_per_block, transfer_pages = 0, copyback_pages = 0;
			/* Log each block valid pages statistics. */
			for (unsigned int chnl_id = 0; chnl_id < channel_count; chnl_id++)
				for (unsigned int chip_id = 0; chip_id < chip_no_per_channel; chip_id++)
					for (unsigned int die_id = 0; die_id < die_no_per_chip; die_id++) {
						for (unsigned int pl_id = 0; pl_id < plane_no_per_die; pl_id++) {
							PlaneBookKeepingType* pbke = block_manager->Get_plane_bookkeeping_entry({ chnl_id, chip_id, die_id, pl_id, 0, 0, 0});
							max_valid_pages = std::max(max_valid_pages, subpages_no_per_block - pbke->Blocks[gc_candidate_sbke->ID].Invalid_page_count);
							min_valid_pages = std::min(min_valid_pages, subpages_no_per_block - pbke->Blocks[gc_candidate_sbke->ID].Invalid_page_count);
						}
					}
			for (unsigned int chnl_id = 0; chnl_id < channel_count; chnl_id++)
				for (unsigned int chip_id = 0; chip_id < chip_no_per_channel; chip_id++)
					for (unsigned int die_id = 0; die_id < die_no_per_chip; die_id++) {
						unsigned int die_transfer_pages = 0;
						for (unsigned int pl_id = 0; pl_id < plane_no_per_die; pl_id++) {
							PlaneBookKeepingType* pbke = block_manager->Get_plane_bookkeeping_entry({ chnl_id, chip_id, die_id, pl_id, 0, 0, 0});
							die_transfer_pages += subpages_no_per_block - pbke->Blocks[gc_candidate_sbke->ID].Invalid_page_count - min_valid_pages;
							copyback_pages += min_valid_pages;
						}
						transfer_pages += die_transfer_pages;
					}

			Increment_ongoing_reclaiming_blocks(gc_candidate_sbke->ID);
			gc_candidate_sbke->ongoing_erase_transactions = channel_count * chip_no_per_channel * die_no_per_chip * plane_no_per_die;

			NVM_Transaction_Flash_ER* gc_erase_trs[channel_count][chip_no_per_channel][die_no_per_chip][plane_no_per_die];
			for (unsigned int chnl_id = 0; chnl_id < channel_count; chnl_id++)
				for (unsigned int chip_id = 0; chip_id < chip_no_per_channel; chip_id++)
					for (unsigned int die_id = 0; die_id < die_no_per_chip; die_id++)
						for (unsigned int pl_id = 0; pl_id < plane_no_per_die; pl_id++) {
							NVM::FlashMemory::Physical_Page_Address gc_candidate_address(chnl_id, chip_id, die_id, pl_id, gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id]->BlockID, 0);
							gc_erase_trs[chnl_id][chip_id][die_id][pl_id] = new NVM_Transaction_Flash_ER(Transaction_Source_Type::GC_WL, gc_candidate_sbke->Stream_id, gc_candidate_address);
							gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id]->Erase_transaction = gc_erase_trs[chnl_id][chip_id][die_id][pl_id];
							block_manager->GC_WL_started(gc_candidate_address);
							block_manager->Get_plane_bookkeeping_entry(gc_candidate_address)->Ongoing_erase_operations.insert(gc_candidate_address.BlockID);
							address_mapping_unit->Set_barrier_for_accessing_physical_block(gc_candidate_address);
						}

			/* 3. Reclaim blocks */
			unsigned long v_pages = 0;
			unsigned long partial_valid_pages = 0, invalid_subpages_in_partial_valid_pages = 0, fullvalidpages = 0;
			INFO("------------------\nVictim: " << gc_candidate_sbke->ID << ", VSubPages: " << gc_candidate_sbke->Valid_pages_count << ", Ratio: " << (double)gc_candidate_sbke->Valid_pages_count / gc_candidate_sbke->Total_pages_count * 100 << "%");

			if (gc_candidate_sbke->Valid_pages_count > 0)
			for (unsigned int page_id = 0; page_id < pages_no_per_block; page_id++) {
				for (unsigned int chnl_id = 0; chnl_id < channel_count; chnl_id++)
					for (unsigned int chip_id = 0; chip_id < chip_no_per_channel; chip_id++)
						for (unsigned int die_id = 0; die_id < die_no_per_chip; die_id++)
							for (unsigned int pl_id = 0; pl_id < plane_no_per_die; pl_id++)  {
								int vsubpages = 0; // valid subpages
								for (unsigned int subpage_id = 0; subpage_id < Device_Parameter_Set::SubpagesPerPage; subpage_id++) {
									if (block_manager->Is_subpage_valid(gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id], page_id * Device_Parameter_Set::SubpagesPerPage + subpage_id)) {
										vsubpages++;
										NVM::FlashMemory::Physical_Page_Address gc_candidate_address(chnl_id, chip_id, die_id, pl_id, gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id]->BlockID, page_id, subpage_id);
										NVM_Transaction_Flash_RD* gc_read = NULL;
										NVM_Transaction_Flash_WR* gc_write = NULL;
										NVM_Transaction_Flash_ER* gc_erase_tr = gc_erase_trs[chnl_id][chip_id][die_id][pl_id];

										LPA_type reverse_lpa = flash_controller->Get_metadata(gc_candidate_address).LPA;

										assert(reverse_lpa != NO_LPA && reverse_lpa != PARITY_LPA);

										v_pages++;
										Stats::Total_page_movements_for_gc++;

										/* PRINT message of page movement. */
										assert(use_copyback == false);
										gc_read = new NVM_Transaction_Flash_RD(Transaction_Source_Type::GC_WL, gc_candidate_sbke->Stream_id, sector_no_per_subpage * SECTOR_SIZE_IN_BYTE, reverse_lpa, address_mapping_unit->Convert_address_to_ppa(gc_candidate_address), gc_candidate_address, NULL, 0, NULL, 0, INVALID_TIME_STAMP);
										gc_write = new NVM_Transaction_Flash_WR(Transaction_Source_Type::GC_WL, gc_candidate_sbke->Stream_id, sector_no_per_subpage * SECTOR_SIZE_IN_BYTE, reverse_lpa, NO_PPA, gc_candidate_address, NULL, 0, gc_read, 0, INVALID_TIME_STAMP);
										gc_write->ExecutionMode = WriteExecutionModeType::SIMPLE;
										gc_write->RelatedErase = gc_erase_tr;
										gc_read->RelatedWrite = gc_write;
										tsu->Submit_transaction(gc_read);//Only the read transaction would be submitted. The Write transaction is submitted when the read transaction is finished and the LPA of the target page is determined

										gc_erase_tr->page_movements++;
									}
								}
								if (vsubpages > 0 && vsubpages < Device_Parameter_Set::SubpagesPerPage) {
									partial_valid_pages++;
									invalid_subpages_in_partial_valid_pages += Device_Parameter_Set::SubpagesPerPage - vsubpages;
								} else if (vsubpages == Device_Parameter_Set::SubpagesPerPage) {
									fullvalidpages++;
								}
							}
			}


			if (__glibc_unlikely(v_pages != gc_candidate_sbke->Valid_pages_count)) {
				ERRO("GC: Superblock " << gc_candidate_sbke->ID << " vPages " << v_pages << " " << gc_candidate_sbke->Valid_pages_count << " ivPages " << gc_candidate_sbke->Invalid_pages_count << " Free blocks " << block_manager->available_free_superblocks);
				PRINT_ERROR("GC: Superblock " << gc_candidate_sbke->ID << " vPages " << v_pages << " " << gc_candidate_sbke->Valid_pages_count << " ivPages " << gc_candidate_sbke->Invalid_pages_count << " Free blocks " << block_manager->available_free_superblocks);
			}

			/* 4. Submit erase transactions and schedule. */
			/* Erase transactions will be submitted until all page_movement_activities finishes. */
			/* If no page_movement_activities, submit erase transactions immediately. */
			for (unsigned int chnl_id = 0; chnl_id < channel_count; chnl_id++)
				for (unsigned int chip_id = 0; chip_id < chip_no_per_channel; chip_id++)
					for (unsigned int die_id = 0; die_id < die_no_per_chip; die_id++)
						for (unsigned int pl_id = 0; pl_id < plane_no_per_die; pl_id++) {
							gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id]->Erase_transaction = gc_erase_trs[chnl_id][chip_id][die_id][pl_id];
							if (gc_candidate_sbke->erase_blocks[chnl_id][chip_id][die_id][pl_id]->Erase_transaction->page_movements == 0) {
								tsu->Submit_transaction(gc_erase_trs[chnl_id][chip_id][die_id][pl_id]);
							}
						}

			tsu->Schedule();
		}
	}

	bool GC_and_WL_Unit_Page_Level::Consume_token()
	{
		if (allocation_mode != Address_Allocation_Mode::SUPERBLOCK_LEVEL) {
			ERRO("ONLY SUPERBLOCK-BASED FTL GC SUPPORT TOKEN-BASED GC!");
			PRINT_ERROR("")
		}

		if (!Is_Token_Based_GC()) {
			return !GC_is_in_urgent_mode(nullptr);
		}

		if (!GC_is_in_urgent_mode(nullptr)) {
			return true;
		}

		if (block_manager->available_free_superblocks < LMAX_THRESHOLD) {
			// always return false, since we must guarantee that there is always one free superblock for GC.
		} else if (block_manager->available_free_superblocks <= L3_THRESHOLD * block_manager->block_no_per_plane) {
			if (token >= L3_INC_TOKENS) {
				token -= L3_INC_TOKENS;
				return true;
			}
		} else if (block_manager->available_free_superblocks <= L2_THRESHOLD * block_manager->block_no_per_plane) {
			if (token >= L2_INC_TOKENS) {
				token -= L2_INC_TOKENS;
				return true;
			}
		} else {
			if (token >= L1_INC_TOKENS) {
				token -= L1_INC_TOKENS;
				return true;
			}
		}

		return false;
	}

	bool GC_and_WL_Unit_Page_Level::Produce_token()
	{
		if (allocation_mode != Address_Allocation_Mode::SUPERBLOCK_LEVEL) {
			ERRO("ONLY SUPERBLOCK-BASED FTL GC SUPPORT TOKEN-BASED GC!");
			PRINT_ERROR("")
		}

		if (!Is_Token_Based_GC())
			return true;

		if (!GC_is_in_urgent_mode(nullptr)) {
			token = 0; // Reset token-based GC when GC is not in urgent mode.
			return false;
		}

		token++;

		return true;
	}
}
