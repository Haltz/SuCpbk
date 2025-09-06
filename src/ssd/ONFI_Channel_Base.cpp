#include "ONFI_Channel_Base.h"


namespace SSD_Components
{
	ONFI_Channel_Base::ONFI_Channel_Base(flash_channel_ID_type channelID, unsigned int chipCount, unsigned int dieCount, unsigned int planeCount, NVM::FlashMemory::Flash_Chip** flashChips, ONFI_Protocol type)
		: ChannelID(channelID), chipCount(chipCount), dieCount(dieCount), planeCount(planeCount), status(BusChannelStatus::IDLE), Chips(flashChips), Type(type)
	{
	}
}
