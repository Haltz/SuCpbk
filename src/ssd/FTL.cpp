#include <stdexcept>
#include <cmath>
#include <chrono>
#include <vector>
#include <random>
#include <map>
#include <functional>
#include <iterator>
#include "../sim/Sim_Defs.h"
#include "../utils/DistributionTypes.h"
#include "../utils/Helper_Functions.h"
#include "FTL.h"
#include "Stats.h"
#include "Device_Parameter_Set.h"

namespace SSD_Components
{
	FTL::FTL(const sim_object_id_type& id, Data_Cache_Manager_Base* data_cache_manager,
		unsigned int channel_no, unsigned int chip_no_per_channel, unsigned int die_no_per_chip, unsigned int plane_no_per_die,
		unsigned int block_no_per_plane, unsigned int page_no_per_block, unsigned int page_size_in_sectors, 
		sim_time_type avg_flash_read_latency, sim_time_type avg_flash_program_latency, 
		double over_provisioning_ratio, unsigned int max_allowed_block_erase_count, int seed) :
		NVM_Firmware(id, data_cache_manager), random_generator(seed),
		channel_no(channel_no), chip_no_per_channel(chip_no_per_channel), die_no_per_chip(die_no_per_chip), plane_no_per_die(plane_no_per_die),
		block_no_per_plane(block_no_per_plane), page_no_per_block(page_no_per_block), page_size_in_sectors(page_size_in_sectors), subpage_size_in_sectors(page_size_in_sectors / Device_Parameter_Set::SubpagesPerPage),
		avg_flash_read_latency(avg_flash_read_latency), avg_flash_program_latency(avg_flash_program_latency),
		over_provisioning_ratio(over_provisioning_ratio), max_allowed_block_erase_count(max_allowed_block_erase_count)
	{
		Stats::Init_stats(channel_no, chip_no_per_channel, die_no_per_chip, plane_no_per_die, block_no_per_plane, page_no_per_block, max_allowed_block_erase_count);
		memset(PlaneID_To_RAIN_GroupID, 0, sizeof(PlaneID_To_RAIN_GroupID));
		memset(PlaneID_ID_In_RAIN_Group, 0, sizeof(PlaneID_ID_In_RAIN_Group));
		for (int i = 0; i < RAIN_Superpage_Size() / RAIN_Stripe_Size(); i++) {
			RAIN_Group_Instances.push_back(RAIN_Group(RAIN_Stripe_Size(), RAIN_Superpage_Size() / RAIN_Stripe_Size(), channel_no, chip_no_per_channel, die_no_per_chip, plane_no_per_die));
		}
		flash_channel_ID_type channel_iter = 0;
		flash_chip_ID_type chip_iter = 0;
		flash_die_ID_type die_iter = 0;
		flash_plane_ID_type plane_iter = 0;
		for (int group_id = 0; group_id < RAIN_Superpage_Size() / RAIN_Stripe_Size(); group_id++) {
			int iter = 0;
			while (iter < RAIN_Stripe_Size()) {
				RAIN_Group_Instances[group_id].Insert_Plane(channel_iter, chip_iter, die_iter, plane_iter);
				PlaneID_To_RAIN_GroupID[channel_iter][chip_iter][die_iter][plane_iter] = group_id;
				PlaneID_ID_In_RAIN_Group[channel_iter][chip_iter][die_iter][plane_iter] = iter;

				channel_iter++;
				if (channel_iter == channel_no) { channel_iter = 0; chip_iter++; }
				if (chip_iter == chip_no_per_channel) { chip_iter = 0; die_iter++; }
				if (die_iter == die_no_per_chip) { die_iter = 0; plane_iter++; }
				if (plane_iter == plane_no_per_die) { plane_iter = 0; }

				iter++;
			}
		}

		memset(RAID_LAYOUT, 0, sizeof(RAID_LAYOUT));
		memset(RAID_LAST_DPAGE, 0, sizeof(RAID_LAST_DPAGE));

		std::vector<std::pair<int, int>> parity_coordinates;
		std::vector<std::pair<int, int>> last_data_coordinates;
		if (Device_Parameter_Set::RLVRAIDLayout) {
			if (RAIN_Stripe_Size() == 4) {
				parity_coordinates = { {3, 0}, {3, 1}, {3, 2}, {3, 3} }; // RLV RAID5 layout, (pageID, planeID)
				last_data_coordinates = { {2, 3} };
			} else if (RAIN_Stripe_Size() == 8) {
				parity_coordinates = { {7, 0}, {7, 1}, {7, 2}, {7, 3}, {3, 4}, {3, 5}, {3, 6}, {3, 7} }; // RLV RAID5 layout, (pageID, planeID)
				last_data_coordinates = { {3, 3}, {7, 7} };
			} else if (RAIN_Stripe_Size() == 16) {
				parity_coordinates = {
					{15, 0}, {15, 1}, {15, 2}, {15, 3}, {11, 4}, {11, 5}, {11, 6}, {11, 7},
					{7, 8}, {7, 9}, {7, 10}, {7, 11}, {3, 12}, {3, 13}, {3, 14}, {3, 15}
				 }; // RLV RAID5 layout, (pageID, planeID)
				last_data_coordinates = {
					{3, 7}, {7, 15}, {11, 15}, {15, 15}
				};
			} else {
				ERRO("RLV RAID5 layout is only supported for stripe size 4 or 8");
			}
		} else {
			if (RAIN_Stripe_Size() == 4) {
				parity_coordinates = { {0, 3}, {1, 2}, {2, 1}, {3, 0} }; // normal RAID5 layout, (pageID, planeID)
				last_data_coordinates = { {0, 2}, {1, 3}, {2, 3}, {3, 3} };
			} else if (RAIN_Stripe_Size() == 8) {
				parity_coordinates = { {0, 7}, {1, 6}, {2, 5}, {3, 4}, {4, 3}, {5, 2}, {6, 1}, {7, 0} }; // normal RAID5 layout, (pageID, planeID)
				last_data_coordinates = { {0, 6}, {1, 7}, {2, 7}, {3, 7}, {4, 7}, {5, 7}, {6, 7}, {7, 7} };
			} else if (RAIN_Stripe_Size() == 16) {
				parity_coordinates = {
					{0, 15}, {1, 14}, {2, 13}, {3, 12}, {4, 11}, {5, 10}, {6, 9}, {7, 8},
					{8, 7}, {9, 6}, {10, 5}, {11, 4}, {12, 3}, {13, 2}, {14, 1}, {15, 0}
				 }; // RLV RAID5 layout, (pageID, planeID)
				last_data_coordinates = {
					{0, 14}, {1, 15}, {2, 15}, {3, 15}, {4, 15}, {5, 15}, {6, 15}, {7, 15},
					{8, 15}, {9, 15}, {10, 15}, {11, 15}, {12, 15}, {13, 15}, {14, 15}, {15, 15}
				};
			} else if (Device_Parameter_Set::use_rain) {
				if (Device_Parameter_Set::Use_Copyback_for_GC) {
					// Superblock-based Copyback RAIN.
				} else {
					// Normal RAIN.
					for (int i = 0; i < RAIN_Stripe_Size(); i++) {
						parity_coordinates.push_back({ i, RAIN_Stripe_Size() - i - 1 });
						if (i == 0) {
							last_data_coordinates.push_back({ 0, RAIN_Stripe_Size() - 2 });
						} else {
							last_data_coordinates.push_back({ i, RAIN_Stripe_Size() - 1 });
						}
					}
				}
			} else {
				ERRO("RAID5 layout is only supported for stripe size 4 or 8");
			}
		}

		if (parity_coordinates.size() != RAIN_Stripe_Size() && !Device_Parameter_Set::Use_Copyback_for_GC) {
			ERRO("RAID5 parity coordinates size is not equal to stripe size");
		}

		for (auto &coord : parity_coordinates) {
			RAID_LAYOUT[coord.first][coord.second] = true;
		}
		for (auto &coord : last_data_coordinates) {
			RAID_LAST_DPAGE[coord.first][coord.second] = true;
		}

		std::cout << "RAID Stripe Size: " << RAIN_Stripe_Size() << ", Superpage Size: " << RAIN_Superpage_Size() << std::endl;

	}

	FTL::~FTL()
	{
		Stats::Clear_stats(channel_no, chip_no_per_channel, die_no_per_chip, plane_no_per_die, block_no_per_plane, page_no_per_block, max_allowed_block_erase_count);
	}

	void FTL::Validate_simulation_config()
	{
		NVM_Firmware::Validate_simulation_config();
		if (this->Data_cache_manager == NULL)
			throw std::logic_error("The cache manager is not set for FTL!");
		if (this->Address_Mapping_Unit == NULL)
			throw std::logic_error("The mapping module is not set for FTL!");
		if (this->BlockManager == NULL)
			throw std::logic_error("The block manager is not set for FTL!");
		if (this->GC_and_WL_Unit == NULL)
			throw std::logic_error("The garbage collector is not set for FTL!");
	}
	void FTL::Perform_precondition(std::vector<Utils::Workload_Statistics*> workload_stats)
	{
		ERRO("FTL::Perform_precondition is not replaced with Warmup_Traces!");
	}
	
	const int PRERUN_TIMES = 1;
	const bool USE_TRACE_TO_WARM = true; // If not, use randomly shuffled subpage/pages to warm up.
	void FTL::Warmup_Traces(stream_id_type stream_id, std::list<LPA_type>* lpas)
	{
		const uint64_t PRERUN_SIZE = Address_Mapping_Unit->Get_device_physical_pages_count() * Device_Parameter_Set::SubpagesPerPage;
		if (USE_TRACE_TO_WARM) {
			uint64_t count = 0, rounds = 0;
			while (rounds++ < PRERUN_TIMES) {
				// Record running time.
				auto start_time = std::chrono::high_resolution_clock::now();
				for (std::list<LPA_type>::iterator lpa = lpas->begin(); lpa != lpas->end(); lpa++) {
					Address_Mapping_Unit->Write_To_Warmup(*lpa, stream_id);
					count++;
				}
			}
		} else {
			std::random_device rd;
			std::mt19937_64 rng(4096);
			std::uniform_int_distribution<int> int_dist(0, Address_Mapping_Unit->Get_logical_subpages_count(stream_id) - 1);
			auto start_time = std::chrono::high_resolution_clock::now();
			uint64_t total_writes = PRERUN_TIMES * Address_Mapping_Unit->Get_device_physical_pages_count() * Device_Parameter_Set::SubpagesPerPage;
			for (int iter = 0; iter < total_writes; iter++) {
				uint64_t count = 0;
				// Record running time.
				Address_Mapping_Unit->Write_To_Warmup(int_dist(rng), stream_id);
				count++;
				if (count % (256 * 1024 * 100) == 0) {
					std::cout << ((count * subpage_size_in_sectors * SECTOR_SIZE_IN_BYTE) >> 30) << " GiB are written to warmup.";
					// cout time.
					auto end_time = std::chrono::high_resolution_clock::now();
					std::chrono::duration<double> elapsed = end_time - start_time;
					std::cout << "Elapsed time: " << elapsed.count() << " s" << std::endl;
				}
			}
		}
	}
	
	void FTL::Fill_device() {
		uint64_t filled_pages_no = 0;
		for (int stream_id = 0; stream_id < Address_Mapping_Unit->Get_no_of_input_streams(); stream_id++) {
			uint64_t total_subpages = Address_Mapping_Unit->Get_logical_subpages_count(stream_id);
			std::vector<uint64_t> lpas(total_subpages);
			for (uint64_t i = 0; i < total_subpages; i++) {
				lpas[i] = i;
			}
			std::default_random_engine rng(2511);
			std::shuffle(lpas.begin(), lpas.end(), rng);

			for (uint64_t i = 0; i < total_subpages; i++) {
				Address_Mapping_Unit->Allocate_address_for_fill_device(stream_id, lpas[i]);
				filled_pages_no++;
			}
			std::cout << "STREAM " << stream_id << " FILLED RANDOMLY. (Last LPA " << filled_pages_no << ", Size " << ((filled_pages_no * subpage_size_in_sectors * SECTOR_SIZE_IN_BYTE) >> 30) << "GiB)" << std::endl;

			// uint64_t pad_lpa = 0;
			
			// while (filled_pages_no % ((RAIN_Superpage_Size() - RAIN_Superpage_Size() / stripe_size /* data pages in a superpage */) * page_no_per_block * Device_Parameter_Set::SubpagesPerPage)) {
			// 	Address_Mapping_Unit->Allocate_address_for_fill_device(stream_id, 0);
			// 	filled_pages_no++;
			// 	pad_lpa++;
			// }
			// std::cout << "Stream " << stream_id << " is Padded with " << pad_lpa << " to align with Super-block Unit. " << (double)filled_pages_no / ((RAIN_Superpage_Size() - RAIN_Superpage_Size() / stripe_size) * page_no_per_block * Device_Parameter_Set::SubpagesPerPage) << " superblocks filled." << std::endl;
		}
	}
	void FTL::Report_results_in_XML(std::string name_prefix, Utils::XmlWriter& xmlwriter)
	{
		std::string tmp = name_prefix + ".FTL";
		xmlwriter.Write_start_element_tag(tmp);

		std::string attr = "Issued_Flash_Read_CMD";
		std::string val = std::to_string(Stats::IssuedReadCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Interleaved_Read_CMD";
		val = std::to_string(Stats::IssuedInterleaveReadCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Multiplane_Read_CMD";
		val = std::to_string(Stats::IssuedMultiplaneReadCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Copyback_Read_CMD";
		val = std::to_string(Stats::IssuedCopybackReadCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Multiplane_Copyback_Read_CMD";
		val = std::to_string(Stats::IssuedMultiplaneCopybackReadCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Program_CMD";
		val = std::to_string(Stats::IssuedProgramCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Interleaved_Program_CMD";
		val = std::to_string(Stats::IssuedInterleaveProgramCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Multiplane_Program_CMD";
		val = std::to_string(Stats::IssuedMultiplaneProgramCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Interleaved_Multiplane_Program_CMD";
		val = std::to_string(Stats::IssuedInterleaveMultiplaneProgramCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Copyback_Program_CMD";
		val = std::to_string(Stats::IssuedCopybackProgramCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Multiplane_Copyback_Program_CMD";
		val = std::to_string(Stats::IssuedMultiplaneCopybackProgramCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Erase_CMD";
		val = std::to_string(Stats::IssuedEraseCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Interleaved_Erase_CMD";
		val = std::to_string(Stats::IssuedInterleaveEraseCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Multiplane_Erase_CMD";
		val = std::to_string(Stats::IssuedMultiplaneEraseCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Interleaved_Multiplane_Erase_CMD";
		val = std::to_string(Stats::IssuedInterleaveMultiplaneEraseCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Suspend_Program_CMD";
		val = std::to_string(Stats::IssuedSuspendProgramCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Suspend_Erase_CMD";
		val = std::to_string(Stats::IssuedSuspendEraseCMD);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Read_CMD_For_Mapping";
		val = std::to_string(Stats::Total_flash_reads_for_mapping);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Issued_Flash_Program_CMD_For_Mapping";
		val = std::to_string(Stats::Total_flash_writes_for_mapping);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "CMT_Hits";
		val = std::to_string(Stats::CMT_hits);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "CMT_Hits_For_Read";
		val = std::to_string(Stats::readTR_CMT_hits);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "CMT_Hits_For_Write";
		val = std::to_string(Stats::writeTR_CMT_hits);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "CMT_Misses";
		val = std::to_string(Stats::CMT_miss);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "CMT_Misses_For_Read";
		val = std::to_string(Stats::readTR_CMT_miss);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "CMT_Misses_For_Write";
		val = std::to_string(Stats::writeTR_CMT_miss);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Total_CMT_Queries";
		val = std::to_string(Stats::total_CMT_queries);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Total_CMT_Queries_For_Reads";
		val = std::to_string(Stats::total_readTR_CMT_queries);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Total_CMT_Queries_For_Writes";
		val = std::to_string(Stats::total_writeTR_CMT_queries);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Total_GC_Executions";
		val = std::to_string(Stats::Total_gc_executions);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Average_Page_Movement_For_GC";
		val = std::to_string(double(Stats::Total_page_movements_for_gc) / double(Stats::Total_gc_executions));
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Total_WL_Executions";
		val = std::to_string(Stats::Total_wl_executions);
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Average_Page_Movement_For_WL";
		val = std::to_string(double(Stats::Total_page_movements_for_wl) / double(Stats::Total_wl_executions));
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Total_GC_Xfer_Bytes";
		val = std::to_string(Stats::total_gc_xfer_bytes);
		xmlwriter.Write_attribute_string_inline(attr, val);

		xmlwriter.Write_end_element_tag();
	}

	void FTL::Start_simulation()
	{
	}

	void FTL::Execute_simulator_event(MQSimEngine::Sim_Event*)
	{
	}

	LPA_type FTL::Convert_host_logical_address_to_device_address(LHA_type lha)
	{
		return lha / subpage_size_in_sectors;
	}

	/* If phy addr stores a parity, return true. */
	bool FTL::is_parity_page_addr_in_RAIN_group(const NVM::FlashMemory::Physical_Page_Address &addr)
	{
		if (!Device_Parameter_Set::use_rain) return false;

		if (Device_Parameter_Set::SubpagesPerPage > 1) {
			// TODO: implement a flexible raid configuration.
			if (Device_Parameter_Set::Use_Copyback_for_GC) {
				// for copyback, the parity pages are in the bottom of the blocks.
				assert(page_no_per_block % RAIN_Stripe_Size() == 0);
				int nr_parity = page_no_per_block / RAIN_Stripe_Size();
				return BlockManager->Get_wf_superblock()->Free_pages_count <= nr_parity * channel_no * chip_no_per_channel * die_no_per_chip * plane_no_per_die * Device_Parameter_Set::SubpagesPerPage + 64;
				// return addr.PageID >= page_no_per_block - nr_parity - 1; // 2MB reserved
			} else {
				// for simplicity, we use a fixed and simple RAID5 layout for normal gc.
				int row = addr.PageID % RAIN_Stripe_Size(), chip_col = (addr.ChipID * channel_no + addr.ChannelID) % RAIN_Stripe_Size();
				return row + chip_col == RAIN_Stripe_Size() - 1;
			}
		}

		ERRO("For now Subpage is not compatible with RAIN.");

		int idx = PlaneID_ID_In_RAIN_Group[addr.ChannelID][addr.ChipID][addr.DieID][addr.PlaneID];
		return RAID_LAYOUT[addr.PageID % RAIN_Stripe_Size()][idx];
	}

	bool FTL::Is_Last_Data_Page_In_RAIN_Group(const NVM::FlashMemory::Physical_Page_Address &addr)
	{
		assert(Device_Parameter_Set::use_rain);
		// For simplicity, we use superpage size.
		assert(RAIN_Superpage_Size() % RAIN_Stripe_Size() == 0);
		assert(page_no_per_block % RAIN_Stripe_Size() == 0);
		if (Device_Parameter_Set::Use_Copyback_for_GC) {
			int nr_parity = page_no_per_block / RAIN_Stripe_Size();
			// reserve space for copyback counts metadata.
			return BlockManager->parities.size() > 0; // in copyback scheme, parities are at the end of the superblock. When superblock has parities, this page is the last page.
			// return addr.PageID == page_no_per_block - nr_parity - 2 && addr.ChannelID == channel_no - 1 && addr.ChipID == chip_no_per_channel - 1 && addr.DieID == die_no_per_chip - 1 && addr.PlaneID == plane_no_per_die - 1 && addr.SubpageID == Device_Parameter_Set::SubpagesPerPage - 1;
		} else {
			int idx = PlaneID_ID_In_RAIN_Group[addr.ChannelID][addr.ChipID][addr.DieID][addr.PlaneID];
			return RAID_LAST_DPAGE[addr.PageID % RAIN_Stripe_Size()][idx];
		}
	}

	void FTL::RAID_Group_ID_Offset(const NVM::FlashMemory::Physical_Page_Address &addr)
	{
		int group_ID = PlaneID_To_RAIN_GroupID[addr.ChannelID][addr.ChipID][addr.DieID][addr.PlaneID];
		int idx = PlaneID_ID_In_RAIN_Group[addr.ChannelID][addr.ChipID][addr.DieID][addr.PlaneID];
		INFO("Group ID: " << group_ID << ", Offset: " << idx << ", Stripe Type: " << addr.PageID % RAIN_Stripe_Size() << ", " << RAIN_Stripe_Size());
	}

	static const std::string priority_order = "CWDPS";
	void FTL::rotate_address(NVM::FlashMemory::Physical_Page_Address &addr)
	{
		bool go_next = true;
		for (int i = 0; i < priority_order.size(); i++) {
			if (go_next == false) break;
			switch (priority_order[i])
			{
			case 'C':
				addr.ChannelID = (addr.ChannelID + 1) % channel_no;
				go_next = (addr.ChannelID == 0);
				break;
			case 'W':
				addr.ChipID = (addr.ChipID + 1) % chip_no_per_channel;
				go_next = (addr.ChipID == 0);
				break;
			case 'D':
				addr.DieID = (addr.DieID + 1) % die_no_per_chip;
				go_next = (addr.DieID == 0);
				break;
			case 'P':
				addr.PlaneID = (addr.PlaneID + 1) % plane_no_per_die;
				go_next = (addr.PlaneID == 0);
				break;
			case 'S':
				addr.SubpageID = (addr.SubpageID + 1) % Device_Parameter_Set::SubpagesPerPage;
				go_next = (addr.SubpageID == 0);
				break;
			default:
				PRINT_ERROR("Invalid priority order for superblock-level address allocation!")
				break;
			}
		}
		if (go_next) addr.PageID++;
	}
}
