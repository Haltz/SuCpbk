#ifndef NVM_TRANSACTION_FLASH_H
#define NVM_TRANSACTION_FLASH_H

#include <string>
#include <list>
#include <set>
#include<cstdint>
#include "../sim/Sim_Defs.h"
#include "../sim/Sim_Event.h"
#include "../sim/Engine.h"
#include "../nvm_chip/flash_memory/FlashTypes.h"
#include "../nvm_chip/flash_memory/Flash_Chip.h"
#include "../nvm_chip/flash_memory/Physical_Page_Address.h"
#include "NVM_Transaction.h"
#include "User_Request.h"

namespace SSD_Components
{
	class User_Request;

	enum class SERVICE_SOURCE { FLASH_MPWB /* flash multi-plane write buffer */,
								FLASH /* directly serviced by NAND */,
								CACHE, /* serviced from cache */
								RAID, /* corrupted reads serviced from RAID reconstruction */
								UNKNOWN
	};

	class NVM_Transaction_Flash : public NVM_Transaction
	{
	public:
		NVM_Transaction_Flash(Transaction_Source_Type source, Transaction_Type type, stream_id_type stream_id,
			unsigned int data_size_in_byte, LPA_type lpa, PPA_type ppa, User_Request* user_request, IO_Flow_Priority_Class::Priority priority_class);
		NVM_Transaction_Flash(Transaction_Source_Type source, Transaction_Type type, stream_id_type stream_id,
			unsigned int data_size_in_byte, LPA_type lpa, PPA_type ppa, const NVM::FlashMemory::Physical_Page_Address& address, User_Request* user_request, IO_Flow_Priority_Class::Priority priority_class);
		NVM::FlashMemory::Physical_Page_Address Address;
		unsigned int Data_and_metadata_size_in_byte; //number of bytes contained in the request: bytes in the real page + bytes of metadata
		unsigned int real_transfer_bytes{0}; // actually, due to subpage mapping, multi-plane write buffer or other reasons, the number of bytes that are transferred to the flash chip may be different from Data_and_metadata_size_in_byte

		LPA_type LPA;
		PPA_type PPA;

		bool SuspendRequired;
		bool Physical_address_determined;
		sim_time_type Estimated_alone_waiting_time;//Used in scheduling methods, such as FLIN, where fairness and QoS is considered in scheduling
		bool FLIN_Barrier;//Especially used in queue reordering in FLIN scheduler

		SERVICE_SOURCE serv_src{SERVICE_SOURCE::UNKNOWN}; //A flag to indicate that the transaction is actually serviced by the flash chip. For example, a read transaction may be serviced by the cache, or serviced by repair via reconstructing data in a RAID stripe, or other possible cases. This flag is set when txn is combined into a command and will be immediately sent to the flash chip.

		bool failure{false}; // if this transaction is failed.

		bool Is_Issued{true};
		bool use_CB{false};

		std::list<NVM_Transaction_Flash *> same_operation_transactions; // For subpage read/write operations, this list contains all transactions that are part of the same page.
	private:

	};
}

#endif // !FLASH_TRANSACTION_H
