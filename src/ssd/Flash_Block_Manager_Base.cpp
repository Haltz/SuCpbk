#include "Flash_Block_Manager.h"
#include <algorithm>

#include "Device_Parameter_Set.h"
namespace SSD_Components
{
	unsigned int Block_Pool_Slot_Type::Page_vector_size = 0;
	Flash_Block_Manager_Base::Flash_Block_Manager_Base(GC_and_WL_Unit_Base* gc_and_wl_unit, Address_Mapping_Unit_Base* address_mapping_unit, unsigned int max_allowed_block_erase_count, unsigned int total_concurrent_streams_no,
		unsigned int channel_count, unsigned int chip_no_per_channel, unsigned int die_no_per_chip, unsigned int plane_no_per_die,
		unsigned int block_no_per_plane, unsigned int page_no_per_block)
		: gc_and_wl_unit(gc_and_wl_unit), address_mapping_unit(address_mapping_unit), max_allowed_block_erase_count(max_allowed_block_erase_count), total_concurrent_streams_no(total_concurrent_streams_no),
		channel_count(channel_count), chip_no_per_channel(chip_no_per_channel), die_no_per_chip(die_no_per_chip), plane_no_per_die(plane_no_per_die),
		block_no_per_plane(block_no_per_plane), pages_no_per_block(page_no_per_block)
	{

		// STATIC allocation mode initilization.
		plane_manager = new PlaneBookKeepingType***[channel_count];
		for (unsigned int channelID = 0; channelID < channel_count; channelID++) {
			plane_manager[channelID] = new PlaneBookKeepingType**[chip_no_per_channel];
			for (unsigned int chipID = 0; chipID < chip_no_per_channel; chipID++) {
				plane_manager[channelID][chipID] = new PlaneBookKeepingType*[die_no_per_chip];
				for (unsigned int dieID = 0; dieID < die_no_per_chip; dieID++) {
					plane_manager[channelID][chipID][dieID] = new PlaneBookKeepingType[plane_no_per_die];

					//Initialize plane book keeping data structure
					for (unsigned int planeID = 0; planeID < plane_no_per_die; planeID++) {
						plane_manager[channelID][chipID][dieID][planeID].Total_pages_count = block_no_per_plane * pages_no_per_block * Device_Parameter_Set::SubpagesPerPage;
						plane_manager[channelID][chipID][dieID][planeID].Free_pages_count = block_no_per_plane * pages_no_per_block * Device_Parameter_Set::SubpagesPerPage;
						plane_manager[channelID][chipID][dieID][planeID].Valid_pages_count = 0;
						plane_manager[channelID][chipID][dieID][planeID].Invalid_pages_count = 0;
						plane_manager[channelID][chipID][dieID][planeID].Ongoing_erase_operations.clear();
						plane_manager[channelID][chipID][dieID][planeID].Blocks = new Block_Pool_Slot_Type[block_no_per_plane];
						
						//Initialize block pool for plane
						for (unsigned int blockID = 0; blockID < block_no_per_plane; blockID++) {
							plane_manager[channelID][chipID][dieID][planeID].Blocks[blockID].BlockID = blockID;
							plane_manager[channelID][chipID][dieID][planeID].Blocks[blockID].Current_page_write_index = 0;
							plane_manager[channelID][chipID][dieID][planeID].Blocks[blockID].current_subpage_write_index = new int[Device_Parameter_Set::SubpagesPerPage];
							memset(plane_manager[channelID][chipID][dieID][planeID].Blocks[blockID].current_subpage_write_index, 0, Device_Parameter_Set::SubpagesPerPage * sizeof(int));
							plane_manager[channelID][chipID][dieID][planeID].Blocks[blockID].Current_status = Block_Service_Status::IDLE;
							plane_manager[channelID][chipID][dieID][planeID].Blocks[blockID].Invalid_page_count = 0;
							plane_manager[channelID][chipID][dieID][planeID].Blocks[blockID].Erase_count = 0;
							plane_manager[channelID][chipID][dieID][planeID].Blocks[blockID].Holds_mapping_data = false;
							plane_manager[channelID][chipID][dieID][planeID].Blocks[blockID].Has_ongoing_gc_wl = false;
							plane_manager[channelID][chipID][dieID][planeID].Blocks[blockID].Erase_transaction = NULL;
							plane_manager[channelID][chipID][dieID][planeID].Blocks[blockID].Ongoing_user_program_count = 0;
							plane_manager[channelID][chipID][dieID][planeID].Blocks[blockID].Ongoing_user_read_count = 0;
							Block_Pool_Slot_Type::Page_vector_size = Device_Parameter_Set::SubpagesPerPage * pages_no_per_block / (sizeof(uint64_t) * 8) + (Device_Parameter_Set::SubpagesPerPage * pages_no_per_block % (sizeof(uint64_t) * 8) == 0 ? 0 : 1);
							plane_manager[channelID][chipID][dieID][planeID].Blocks[blockID].Invalid_page_bitmap = new uint64_t[Block_Pool_Slot_Type::Page_vector_size];
							for (unsigned int i = 0; i < Block_Pool_Slot_Type::Page_vector_size; i++) {
								plane_manager[channelID][chipID][dieID][planeID].Blocks[blockID].Invalid_page_bitmap[i] = All_VALID_PAGE;
							}
							plane_manager[channelID][chipID][dieID][planeID].Add_to_free_block_pool(&plane_manager[channelID][chipID][dieID][planeID].Blocks[blockID], false);
						}
						plane_manager[channelID][chipID][dieID][planeID].Data_wf = new Block_Pool_Slot_Type*[total_concurrent_streams_no];
						plane_manager[channelID][chipID][dieID][planeID].Translation_wf = new Block_Pool_Slot_Type*[total_concurrent_streams_no];
						plane_manager[channelID][chipID][dieID][planeID].GC_wf = new Block_Pool_Slot_Type*[total_concurrent_streams_no];
					}
				}
			}
		}
		// Superblock dynamic allocation initilization.
		// We assume each superblock is composed of the erase blocks with same id from all planes.
		superblock_manager = new SuperblockBookKeepingType[block_no_per_plane];
		for (unsigned int superblockID = 0; superblockID < block_no_per_plane; superblockID++) {
			superblock_manager[superblockID].Total_pages_count = channel_count * chip_no_per_channel * die_no_per_chip * plane_no_per_die * pages_no_per_block * Device_Parameter_Set::SubpagesPerPage;
			superblock_manager[superblockID].Free_pages_count = channel_count * chip_no_per_channel * die_no_per_chip * plane_no_per_die * pages_no_per_block * Device_Parameter_Set::SubpagesPerPage;
			superblock_manager[superblockID].Valid_pages_count = 0;
			superblock_manager[superblockID].Invalid_pages_count = 0;
			superblock_manager[superblockID].ongoing_erase_transactions = 0;
			superblock_manager[superblockID].ongoing_program_transactions = 0;
			superblock_manager[superblockID].allocated = false;
			superblock_manager[superblockID].ID = superblockID;
			superblock_manager[superblockID].SetFlashBlockManager(this);
			superblock_manager[superblockID].PassConf(channel_count, chip_no_per_channel, die_no_per_chip, plane_no_per_die, block_no_per_plane, pages_no_per_block);
			/* superblockID-th erase block of each plane is picked for superblock-ID. */
			superblock_manager[superblockID].erase_blocks = new Block_Pool_Slot_Type****[channel_count];
			for (unsigned int chnl_id = 0; chnl_id < channel_count; chnl_id++) {
				superblock_manager[superblockID].erase_blocks[chnl_id] = new Block_Pool_Slot_Type***[chip_no_per_channel];
				for (unsigned int chip_id = 0; chip_id < chip_no_per_channel; chip_id++) {
					superblock_manager[superblockID].erase_blocks[chnl_id][chip_id] = new Block_Pool_Slot_Type**[die_no_per_chip];
					for (unsigned int die_id = 0; die_id < die_no_per_chip; die_id++) {
						superblock_manager[superblockID].erase_blocks[chnl_id][chip_id][die_id] = new Block_Pool_Slot_Type*[plane_no_per_die];
						for (unsigned int pl_id = 0; pl_id < plane_no_per_die; pl_id++) {
							superblock_manager[superblockID].erase_blocks[chnl_id][chip_id][die_id][pl_id] = &plane_manager[chnl_id][chip_id][die_id][pl_id].Blocks[superblockID];
							plane_manager[chnl_id][chip_id][die_id][pl_id].Blocks[superblockID].sbke = &superblock_manager[superblockID];
						}
					}
				}
			}
		}

		available_free_superblocks = block_no_per_plane;
	}

	Flash_Block_Manager_Base::~Flash_Block_Manager_Base() 
	{
		for (unsigned int channel_id = 0; channel_id < channel_count; channel_id++) {
			for (unsigned int chip_id = 0; chip_id < chip_no_per_channel; chip_id++) {
				for (unsigned int die_id = 0; die_id < die_no_per_chip; die_id++) {
					for (unsigned int plane_id = 0; plane_id < plane_no_per_die; plane_id++) {
						for (unsigned int blockID = 0; blockID < block_no_per_plane; blockID++) {
							delete[] plane_manager[channel_id][chip_id][die_id][plane_id].Blocks[blockID].Invalid_page_bitmap;
						}
						delete[] plane_manager[channel_id][chip_id][die_id][plane_id].Blocks;
						delete[] plane_manager[channel_id][chip_id][die_id][plane_id].GC_wf;
						delete[] plane_manager[channel_id][chip_id][die_id][plane_id].Data_wf;
						delete[] plane_manager[channel_id][chip_id][die_id][plane_id].Translation_wf;
					}
					delete[] plane_manager[channel_id][chip_id][die_id];
				}
				delete[] plane_manager[channel_id][chip_id];
			}
			delete[] plane_manager[channel_id];
		}
		delete[] plane_manager;


		for (unsigned int superblockID = 0; superblockID < block_no_per_plane; superblockID++) {
			for (unsigned int chnl_id = 0; chnl_id < channel_count; chnl_id++) {
				for (unsigned int chip_id = 0; chip_id < chip_no_per_channel; chip_id++) {
					for (unsigned int die_id = 0; die_id < die_no_per_chip; die_id++) {
						delete[] superblock_manager[superblockID].erase_blocks[chnl_id][chip_id][die_id];
					}
				}
			}
		}
		delete[] superblock_manager;
	}

	void Flash_Block_Manager_Base::Set_GC_and_WL_Unit(GC_and_WL_Unit_Base* gcwl)
	{
		this->gc_and_wl_unit = gcwl;
		gcwl->SetAddressAllocationMode(allocation_mode);
	}

	void Flash_Block_Manager_Base::Set_Address_Mapping_Unit(Address_Mapping_Unit_Base* amu)
	{
		this->address_mapping_unit = amu;
	}

	void Flash_Block_Manager_Base::SetAddressAllocationMode(Address_Allocation_Mode mode)
	{
		allocation_mode = mode;

		if (mode == Address_Allocation_Mode::STATIC) {
			for (unsigned int channelID = 0; channelID < channel_count; channelID++) {
				plane_manager[channelID] = new PlaneBookKeepingType**[chip_no_per_channel];
				for (unsigned int chipID = 0; chipID < chip_no_per_channel; chipID++) {
					plane_manager[channelID][chipID] = new PlaneBookKeepingType*[die_no_per_chip];
					for (unsigned int dieID = 0; dieID < die_no_per_chip; dieID++) {
					//Initialize plane book keeping data structure
						for (unsigned int planeID = 0; planeID < plane_no_per_die; planeID++) {
							for (unsigned int stream_cntr = 0; stream_cntr < total_concurrent_streams_no; stream_cntr++) {
								plane_manager[channelID][chipID][dieID][planeID].Data_wf[stream_cntr] = plane_manager[channelID][chipID][dieID][planeID].Get_a_free_block(stream_cntr, false);
								plane_manager[channelID][chipID][dieID][planeID].Translation_wf[stream_cntr] = plane_manager[channelID][chipID][dieID][planeID].Get_a_free_block(stream_cntr, true);
								plane_manager[channelID][chipID][dieID][planeID].GC_wf[stream_cntr] = plane_manager[channelID][chipID][dieID][planeID].Get_a_free_block(stream_cntr, false);
							}
						}
					}
				}
			}
		} else {
			for (unsigned int superblockID = 0; superblockID < block_no_per_plane; superblockID++) {
				superblock_manager[superblockID].Reset_wf();
			}
		}
	}

	void Block_Pool_Slot_Type::Erase()
	{
		Current_page_write_index = 0;
		memset(current_subpage_write_index, 0, Device_Parameter_Set::SubpagesPerPage * sizeof(int));
		Invalid_page_count = 0;
		Erase_count++;
		for (unsigned int i = 0; i < Block_Pool_Slot_Type::Page_vector_size; i++) {
			Invalid_page_bitmap[i] = All_VALID_PAGE;
		}
		Stream_id = NO_STREAM;
		Holds_mapping_data = false;
		Erase_transaction = NULL;
	}

	Block_Pool_Slot_Type* PlaneBookKeepingType::Get_a_free_block(stream_id_type stream_id, bool for_mapping_data)
	{
		Block_Pool_Slot_Type* new_block = NULL;
		new_block = (*Free_block_pool.begin()).second;//Assign a new write frontier block
		if (Free_block_pool.size() == 0) {
			PRINT_ERROR("Requesting a free block from an empty pool!")
		}
		Free_block_pool.erase(Free_block_pool.begin());
		new_block->Stream_id = stream_id;
		new_block->Holds_mapping_data = for_mapping_data;
		Block_usage_history.push(new_block->BlockID);

		if (for_mapping_data) {
			std::cout << "Not supported in Ideal Mapping Mode." << std::endl;
		}

		return new_block;
	}
	
	void PlaneBookKeepingType::Check_bookkeeping_correctness(const NVM::FlashMemory::Physical_Page_Address& plane_address)
	{
		if (Total_pages_count != Free_pages_count + Valid_pages_count + Invalid_pages_count) {
			PRINT_ERROR("Inconsistent status in the plane bookkeeping record!")
		}
		if (Free_pages_count == 0) {
			PRINT_ERROR("Plane " << "@" << plane_address.ChannelID << "@" << plane_address.ChipID << "@" << plane_address.DieID << "@" << plane_address.PlaneID << " pool size: " << Get_free_block_pool_size() << " ran out of free pages! Bad resource management! It is not safe to continue simulation!");
		}
	}

	unsigned int PlaneBookKeepingType::Get_free_block_pool_size()
	{
		return (unsigned int)Free_block_pool.size();
	}

	void PlaneBookKeepingType::Add_to_free_block_pool(Block_Pool_Slot_Type* block, bool consider_dynamic_wl)
	{
		if (consider_dynamic_wl) {
			std::pair<unsigned int, Block_Pool_Slot_Type*> entry(block->Erase_count, block);
			Free_block_pool.insert(entry);
		} else {
			std::pair<unsigned int, Block_Pool_Slot_Type*> entry(0, block);
			Free_block_pool.insert(entry);
		}
	}

	void SuperblockBookKeepingType::PassConf(unsigned chnl, unsigned chip, unsigned die, unsigned plane, unsigned block, unsigned page)
	{
		channel_count = chnl;
		chip_no_per_channel = chip;
		die_no_per_chip = die;
		plane_no_per_die = plane;
		block_no_per_plane = block;
		pages_no_per_block = page;
	}

	bool SuperblockBookKeepingType::is_addr_allocated(const NVM::FlashMemory::Physical_Page_Address &addr)
	{
		return erase_blocks[addr.ChannelID][addr.ChipID][addr.DieID][addr.PlaneID]->current_subpage_write_index[addr.SubpageID] > addr.PageID;
	}

	static const std::string priority_order = "CWDPS";
	void SuperblockBookKeepingType::advance_write_frontier()
	{
		bool go_next = true;
		while (go_next) {
			fbm_->get_ftl()->rotate_address(wf_addr);
			if (wf_addr.PageID == pages_no_per_block) return;

			if (fbm_->get_ftl()->is_parity_page_addr_in_RAIN_group(wf_addr)) {
				// this address is for parity page allocation.
				// for parity page allocation, we do only need to decrement free page counter and no need to increment valid page counter.
				Inc_valid_page_counter(wf_addr);
				fbm_->Invalidate_page_in_block(Stream_id, wf_addr);
				fbm_->parities.push_back(wf_addr);
				go_next = true; // continue to increment the address. because it is a parity page.
			} else if (is_addr_allocated(wf_addr)) {
				// continue to increment the address. because it is already allocated. It only happens in FTL with copyback-based GC.
				assert(Device_Parameter_Set::Use_Copyback_for_GC);
				go_next = true;
			} else {
				go_next = false;
			}
		}
		wf_addr.BlockID = erase_blocks[wf_addr.ChannelID][wf_addr.ChipID][wf_addr.DieID][wf_addr.PlaneID]->BlockID;
	}

	NVM::FlashMemory::Physical_Page_Address SuperblockBookKeepingType::Allocate_write_address(const NVM::FlashMemory::Physical_Page_Address *column_address_constraint)
	{
		bool next_increment = true;
		NVM::FlashMemory::Physical_Page_Address target_addr = Get_wf();
		
		if (target_addr.PageID == pages_no_per_block) {
			/* Immitately return target address to make the upper layer aware this superblock is out of free pages. */
			return target_addr;
		}

		if (column_address_constraint) {
			// INFO("[Copyback Allocation Start] " << (*column_address_constraint).toString());
		}

		if (column_address_constraint == nullptr) {
			while (is_addr_allocated(target_addr)) {
				advance_write_frontier();
				target_addr = Get_wf();
			}
			advance_write_frontier();
			last_written_wf_addr_ = target_addr;
		} else {
			// Copyback requires that the target address is the same as the column address constraint.
			// column_address_constraint should have valid CWDPS values.
			// TODO: Currently, RAIN (or RAID) is not supported in MROW copyback mode.
			target_addr = *column_address_constraint;
			target_addr.PageID = erase_blocks[target_addr.ChannelID][target_addr.ChipID][target_addr.DieID][target_addr.PlaneID]->current_subpage_write_index[target_addr.SubpageID];
			target_addr.BlockID = erase_blocks[target_addr.ChannelID][target_addr.ChipID][target_addr.DieID][target_addr.PlaneID]->BlockID;
			assert(target_addr.PageID < pages_no_per_block);
		}

		Inc_valid_page_counter(target_addr); // increment counter for page allocation.
		// decltype(target_addr) addr = {0,6,0,3,49,966,3};
		// if (target_addr == addr) {
		// 	std::cout << "BREAKPOINT" << std::endl;
		// }
		return target_addr;
	}

	void SuperblockBookKeepingType::Reset_wf()
	{
		wf_addr.ChannelID = wf_addr.ChipID = wf_addr.DieID = wf_addr.PlaneID = wf_addr.PageID = wf_addr.SubpageID = 0;
		wf_addr.BlockID = erase_blocks[0][0][0][0]->BlockID;

		last_written_wf_addr_ = wf_addr;
	}

	void SuperblockBookKeepingType::Inc_valid_page_counter(const NVM::FlashMemory::Physical_Page_Address &addr) {
		Valid_pages_count++;
		Free_pages_count--;

		auto plane_record = fbm_->Get_plane_bookkeeping_entry(addr);
		plane_record->Valid_pages_count++;
		plane_record->Free_pages_count--;

		erase_blocks[addr.ChannelID][addr.ChipID][addr.DieID][addr.PlaneID]->Current_page_write_index++;
		erase_blocks[addr.ChannelID][addr.ChipID][addr.DieID][addr.PlaneID]->current_subpage_write_index[addr.SubpageID]++;
		// No need to set invalid bitmap beacuse it is all 1s at the beginning.
	}

	void SuperblockBookKeepingType::Invalidate_page_in_superblock(const NVM::FlashMemory::Physical_Page_Address &addr) {
		Valid_pages_count--;
		Invalid_pages_count++;

		if (!fbm_->Is_subpage_valid(erase_blocks[addr.ChannelID][addr.ChipID][addr.DieID][addr.PlaneID], addr.PageID * Device_Parameter_Set::SubpagesPerPage + addr.SubpageID)) {
			ERRO("Invalidate a page twice.");
		}

		erase_blocks[addr.ChannelID][addr.ChipID][addr.DieID][addr.PlaneID]->Invalid_page_count++;
		uint64_t pgid = addr.PageID * Device_Parameter_Set::SubpagesPerPage + addr.SubpageID;
		erase_blocks[addr.ChannelID][addr.ChipID][addr.DieID][addr.PlaneID]->Invalid_page_bitmap[pgid / 64] |= (1ULL << (pgid % 64));

		auto plane_record = fbm_->Get_plane_bookkeeping_entry(addr);
		plane_record->Valid_pages_count--;
		plane_record->Invalid_pages_count++;
	}

	unsigned int Flash_Block_Manager_Base::Get_min_max_erase_difference(const NVM::FlashMemory::Physical_Page_Address& plane_address)
	{
		unsigned int min_erased_block = 0;
		unsigned int max_erased_block = 0;
		PlaneBookKeepingType *plane_record = &plane_manager[plane_address.ChannelID][plane_address.ChipID][plane_address.DieID][plane_address.PlaneID];

		for (unsigned int i = 1; i < block_no_per_plane; i++) {
			if (plane_record->Blocks[i].Erase_count > plane_record->Blocks[max_erased_block].Erase_count) {
				max_erased_block = i;
			}
			if (plane_record->Blocks[i].Erase_count < plane_record->Blocks[min_erased_block].Erase_count) {
				min_erased_block = i;
			}
		}

		return max_erased_block - min_erased_block;
	}

	flash_block_ID_type Flash_Block_Manager_Base::Get_coldest_block_id(const NVM::FlashMemory::Physical_Page_Address& plane_address)
	{
		unsigned int min_erased_block = 0;
		PlaneBookKeepingType *plane_record = &plane_manager[plane_address.ChannelID][plane_address.ChipID][plane_address.DieID][plane_address.PlaneID];

		for (unsigned int i = 1; i < block_no_per_plane; i++) {
			if (plane_record->Blocks[i].Erase_count < plane_record->Blocks[min_erased_block].Erase_count) {
				min_erased_block = i;
			}
		}
		
		return min_erased_block;
	}

	PlaneBookKeepingType* Flash_Block_Manager_Base::Get_plane_bookkeeping_entry(const NVM::FlashMemory::Physical_Page_Address& plane_address)
	{
		return &(plane_manager[plane_address.ChannelID][plane_address.ChipID][plane_address.DieID][plane_address.PlaneID]);
	}

	bool Flash_Block_Manager_Base::Block_has_ongoing_gc_wl(const NVM::FlashMemory::Physical_Page_Address& block_address)
	{
		PlaneBookKeepingType *plane_record = &plane_manager[block_address.ChannelID][block_address.ChipID][block_address.DieID][block_address.PlaneID];
		return plane_record->Blocks[block_address.BlockID].Has_ongoing_gc_wl;
	}
	
	bool Flash_Block_Manager_Base::Can_execute_gc_wl(const NVM::FlashMemory::Physical_Page_Address& block_address)
	{
		PlaneBookKeepingType *plane_record = &plane_manager[block_address.ChannelID][block_address.ChipID][block_address.DieID][block_address.PlaneID];
		return (plane_record->Blocks[block_address.BlockID].Ongoing_user_program_count + plane_record->Blocks[block_address.BlockID].Ongoing_user_read_count == 0);
	}
	
	void Flash_Block_Manager_Base::GC_WL_started(const NVM::FlashMemory::Physical_Page_Address& block_address)
	{
		PlaneBookKeepingType *plane_record = &plane_manager[block_address.ChannelID][block_address.ChipID][block_address.DieID][block_address.PlaneID];
		plane_record->Blocks[block_address.BlockID].Has_ongoing_gc_wl = true;
	}

	void Flash_Block_Manager_Base::program_transaction_issued(const NVM::FlashMemory::Physical_Page_Address& page_address)
	{
		PlaneBookKeepingType *plane_record = &plane_manager[page_address.ChannelID][page_address.ChipID][page_address.DieID][page_address.PlaneID];
		plane_record->Blocks[page_address.BlockID].Ongoing_user_program_count++;
		plane_record->Blocks[page_address.BlockID].sbke->ongoing_program_transactions++;
	}
	
	void Flash_Block_Manager_Base::Read_transaction_issued(const NVM::FlashMemory::Physical_Page_Address& page_address)
	{
		PlaneBookKeepingType *plane_record = &plane_manager[page_address.ChannelID][page_address.ChipID][page_address.DieID][page_address.PlaneID];
		plane_record->Blocks[page_address.BlockID].Ongoing_user_read_count++;
		plane_record->Blocks[page_address.BlockID].sbke->ongoing_read_transactions++;
	}

	void Flash_Block_Manager_Base::Program_transaction_serviced(const NVM::FlashMemory::Physical_Page_Address& page_address)
	{
		PlaneBookKeepingType *plane_record = &plane_manager[page_address.ChannelID][page_address.ChipID][page_address.DieID][page_address.PlaneID];
		if (plane_record->Blocks[page_address.BlockID].Ongoing_user_program_count == 0) {
			ERRO("The number of ongoing program transactions is already zero!")
		}
		if (plane_record->Blocks[page_address.BlockID].sbke->ongoing_program_transactions == 0) {
			ERRO("The number of ongoing program transactions in the superblock is already zero!")
		}
		plane_record->Blocks[page_address.BlockID].Ongoing_user_program_count--;
		plane_record->Blocks[page_address.BlockID].sbke->ongoing_program_transactions--;
	}

	void Flash_Block_Manager_Base::Read_transaction_serviced(const NVM::FlashMemory::Physical_Page_Address& page_address)
	{
		PlaneBookKeepingType *plane_record = &plane_manager[page_address.ChannelID][page_address.ChipID][page_address.DieID][page_address.PlaneID];
		if (plane_record->Blocks[page_address.BlockID].Ongoing_user_read_count == 0) {
			ERRO("The number of ongoing read transactions is already zero!")
		}
		if (plane_record->Blocks[page_address.BlockID].sbke->ongoing_read_transactions == 0) {
			ERRO("The number of ongoing read transactions in the superblock is already zero!")
		}
		plane_record->Blocks[page_address.BlockID].Ongoing_user_read_count--;
		plane_record->Blocks[page_address.BlockID].sbke->ongoing_read_transactions--;
	}
	
	bool Flash_Block_Manager_Base::Is_having_ongoing_program(const NVM::FlashMemory::Physical_Page_Address& block_address)
	{
		PlaneBookKeepingType *plane_record = &plane_manager[block_address.ChannelID][block_address.ChipID][block_address.DieID][block_address.PlaneID];
		return plane_record->Blocks[block_address.BlockID].Ongoing_user_program_count > 0;
	}

	void Flash_Block_Manager_Base::GC_WL_finished(const NVM::FlashMemory::Physical_Page_Address& block_address)
	{
		PlaneBookKeepingType *plane_record = &plane_manager[block_address.ChannelID][block_address.ChipID][block_address.DieID][block_address.PlaneID];
		plane_record->Blocks[block_address.BlockID].Has_ongoing_gc_wl = false;
	}
	
	bool Flash_Block_Manager_Base::Is_subpage_valid(Block_Pool_Slot_Type* block, flash_page_ID_type page_id)
	{
		if ((block->Invalid_page_bitmap[page_id / 64] & (((uint64_t)1) << (page_id % 64))) == 0) {
			return true;
		}
		return false;
	}

	bool Flash_Block_Manager_Base::Is_RAIN_EFFIR_mode()
	{
		return Device_Parameter_Set::Enable_RAIN_EFFIR;
	}

	bool Flash_Block_Manager_Base::Is_RAIN_mode()
	{
		return Device_Parameter_Set::Enable_RAIN;
	}
}
