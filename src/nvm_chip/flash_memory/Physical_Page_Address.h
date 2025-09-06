#ifndef PHYSICAL_PAGE_ADDRESS_H
#define PHYSICAL_PAGE_ADDRESS_H

#include "../NVM_Memory_Address.h"
#include "FlashTypes.h"

namespace NVM
{
	namespace FlashMemory
	{
		class Physical_Page_Address : public NVM_Memory_Address
		{
		private:
			static bool block_address_constraint_for_multiplane;//Block address of the commands to neighbor planes must be identical for multiplane command execution
		public:
			flash_channel_ID_type ChannelID;
			flash_chip_ID_type ChipID;        //The flashchip ID inside its channel
			flash_die_ID_type DieID;
			flash_plane_ID_type PlaneID;
			flash_block_ID_type BlockID;
			flash_page_ID_type PageID;
			flash_subpage_ID_type SubpageID;

			// Physical_Page_Address(const flash_channel_ID_type channel_id = NO_CHANNEL, const flash_chip_ID_type chip_id = NO_CHIP, const flash_die_ID_type die_id = NO_DIE, const flash_plane_ID_type plane_id = NO_PLANE, const flash_block_ID_type block_id = NO_BLOCK, const flash_page_ID_type page_id = NO_PAGE)
			Physical_Page_Address(const flash_channel_ID_type channel_id = 0, const flash_chip_ID_type chip_id = 0, const flash_die_ID_type die_id = 0, const flash_plane_ID_type plane_id = 0, const flash_block_ID_type block_id = 0, const flash_page_ID_type page_id = 0, const flash_page_ID_type subpage_id = 0)	
			{
				ChannelID = channel_id;
				ChipID = chip_id;
				DieID = die_id;
				PlaneID = plane_id;
				BlockID = block_id;
				PageID = page_id;
				SubpageID = subpage_id;
			}

			Physical_Page_Address(const Physical_Page_Address& addressToCopy)
			{
				ChannelID = addressToCopy.ChannelID;
				ChipID = addressToCopy.ChipID;
				DieID = addressToCopy.DieID;
				PlaneID = addressToCopy.PlaneID;
				BlockID = addressToCopy.BlockID;
				PageID = addressToCopy.PageID;
				SubpageID = addressToCopy.SubpageID;
			}

			static void SetBlockAddressConstraint(const bool BAConstraint)
			{
				block_address_constraint_for_multiplane = BAConstraint;
			}

			const std::string toString() const
			{
				return std::to_string(ChannelID) + "," + std::to_string(ChipID) + "," + std::to_string(DieID) + "," + std::to_string(PlaneID) + "," + std::to_string(BlockID) + "," + std::to_string(PageID) + ",(" + std::to_string(SubpageID) + ")";
			}

			bool operator== (const Physical_Page_Address& other) const
			{
				return ChannelID == other.ChannelID && ChipID == other.ChipID && DieID == other.DieID && PlaneID == other.PlaneID && BlockID == other.BlockID && PageID == other.PageID && SubpageID == other.SubpageID;
			}

			bool BUGGY() {
				return !(ChannelID < 4 && ChipID < 8 && DieID == 0 && PlaneID < 4 && BlockID < 30 && PageID < 1024 && SubpageID < 4);
			}
		};
	}
}
#endif // !PageAddress_H
