#include "NVM_PHY_ONFI.h"
#include <random>

namespace SSD_Components {
	static std::mt19937_64 rng(2024);
	static const double UBER = 0.0000;

	void NVM_PHY_ONFI::ConnectToTransactionServicedSignal(TransactionServicedHandlerType function)
	{
		connectedTransactionServicedHandlers.push_back(function);
	}

	/*
	* Different FTL components maybe waiting for a transaction to be finished:
	* HostInterface: For user reads and writes
	* Address_Mapping_Unit: For mapping reads and writes
	* TSU: For the reads that must be finished for partial writes (first read non updated parts of page data and then merge and write them into the new page)
	* GarbageCollector: For gc reads, writes, and erases
	*/
	void NVM_PHY_ONFI::broadcastTransactionServicedSignal(NVM_Transaction_Flash* transaction)
	{
		/* Read Retry. */
		if (transaction->Type == Transaction_Type::READ && transaction->serv_src == SERVICE_SOURCE::FLASH && transaction->Source != Transaction_Source_Type::REPAIR) {
			NVM_Transaction_Flash_RD *r = static_cast<NVM_Transaction_Flash_RD*>(transaction);
			std::uniform_real_distribution<double> unif(0, 1);
			if (unif(rng) < UBER) {
				r->failure = true;
				r->serv_src = SERVICE_SOURCE::RAID;
				for (std::vector<TransactionServicedHandlerType>::iterator it = connectedTransactionServicedHandlers.begin();
					it != connectedTransactionServicedHandlers.end(); it++) {
					(*it)(transaction);
				}
				r->failure = false;
				return;
			}
		}
		transaction->failure = false;
		for (std::vector<TransactionServicedHandlerType>::iterator it = connectedTransactionServicedHandlers.begin();
			it != connectedTransactionServicedHandlers.end(); it++) {
			(*it)(transaction);
		}
		delete transaction;//This transaction has been consumed and no more needed
	}

	void NVM_PHY_ONFI::ConnectToChannelIdleSignal(ChannelIdleHandlerType function)
	{
		connectedChannelIdleHandlers.push_back(function);
	}

	void NVM_PHY_ONFI::broadcastChannelIdleSignal(flash_channel_ID_type channelID)
	{
		if (Get_channel_status(channelID) != BusChannelStatus::IDLE) {
			PRINT_ERROR("Channel " << channelID << " is not idle while broadcasting idle signal!")
		}
		for (std::vector<ChannelIdleHandlerType>::iterator it = connectedChannelIdleHandlers.begin();
			it != connectedChannelIdleHandlers.end(); it++) {
			(*it)(channelID);
		}
	}

	void NVM_PHY_ONFI::ConnectToChipIdleSignal(ChipIdleHandlerType function)
	{
		connectedChipIdleHandlers.push_back(function);
	}

	void NVM_PHY_ONFI::broadcastChipIdleSignal(NVM::FlashMemory::Flash_Chip* chip)
	{
		for (std::vector<ChipIdleHandlerType>::iterator it = connectedChipIdleHandlers.begin();
			it != connectedChipIdleHandlers.end(); it++) {
			(*it)(chip);
		}
	}
}