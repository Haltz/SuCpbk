#ifndef NVM_TRANSACTION_FLASH_RD_H
#define NVM_TRANSACTION_FLASH_RD_H

#include "../nvm_chip/flash_memory/FlashTypes.h"
#include "NVM_Transaction_Flash.h"
#include "Flash_Transaction_Queue.h"


namespace SSD_Components
{
	class NVM_Transaction_Flash_WR;
	class NVM_Transaction_Flash_Repair_RD;
	class NVM_Transaction_Flash_RD : public NVM_Transaction_Flash
	{
	public:
		NVM_Transaction_Flash_RD(Transaction_Source_Type source, stream_id_type stream_id,
			unsigned int data_size_in_byte, LPA_type lpa, PPA_type ppa,
			SSD_Components::User_Request* related_user_IO_request, NVM::memory_content_type content, NVM_Transaction_Flash_WR* related_write,
			page_status_type read_sectors_bitmap, data_timestamp_type data_timestamp);
		NVM_Transaction_Flash_RD(Transaction_Source_Type source, stream_id_type stream_id,
			unsigned int data_size_in_byte, LPA_type lpa, PPA_type ppa, const NVM::FlashMemory::Physical_Page_Address& address,
			SSD_Components::User_Request* related_user_IO_request, NVM::memory_content_type content, NVM_Transaction_Flash_WR* related_write,
			page_status_type read_sectors_bitmap, data_timestamp_type data_timestamp);
		NVM_Transaction_Flash_RD(Transaction_Source_Type source, stream_id_type stream_id,
			unsigned int data_size_in_byte, LPA_type lpa, PPA_type ppa,
			SSD_Components::User_Request* related_user_IO_request, IO_Flow_Priority_Class::Priority priority_class, NVM::memory_content_type content,
			page_status_type read_sectors_bitmap, data_timestamp_type data_timestamp);
		NVM_Transaction_Flash_RD(Transaction_Source_Type source, stream_id_type stream_id,
			unsigned int data_size_in_byte, LPA_type lpa, PPA_type ppa,
			SSD_Components::User_Request* related_user_IO_request, NVM::memory_content_type content,
			page_status_type read_sectors_bitmap, data_timestamp_type data_timestamp);
		NVM::memory_content_type Content; //The content of this transaction
		NVM_Transaction_Flash_WR* RelatedWrite;		//Is this read request related to another write request and provides update data (for partial page write)
		page_status_type read_sectors_bitmap;
		data_timestamp_type DataTimeStamp;

		std::vector<SSD_Components::NVM_Transaction_Flash_Repair_RD*> wait_repair_read_transactions; /* the repair read transactions issued but not finished. */
		int ongoing_repair_txn_counter{0}; /* the repair read transactions issued but not finished. */
		int exec_started_repair_txn_counter{0}; /* the repair read transactions issued, starting execution but not yet finished. */
		int total_repair_txn_counter{0}; /* the total repair read transactions */

		/* Read retry mechanism. */
		int retry_count{0};
		bool is_metadata_page{false};
	};

	class NVM_Transaction_Flash_Repair_RD : public NVM_Transaction_Flash_RD
	{
	public:
		NVM_Transaction_Flash_Repair_RD(Transaction_Source_Type source, stream_id_type stream_id,
			unsigned int data_size_in_byte, LPA_type lpa, PPA_type ppa,
			SSD_Components::User_Request* related_user_IO_request, NVM::memory_content_type content, NVM_Transaction_Flash_WR* related_write,
			page_status_type read_sectors_bitmap, data_timestamp_type data_timestamp);
		NVM_Transaction_Flash_Repair_RD(Transaction_Source_Type source, stream_id_type stream_id,
			unsigned int data_size_in_byte, LPA_type lpa, PPA_type ppa, const NVM::FlashMemory::Physical_Page_Address& address,
			SSD_Components::User_Request* related_user_IO_request, NVM::memory_content_type content, NVM_Transaction_Flash_WR* related_write,
			page_status_type read_sectors_bitmap, data_timestamp_type data_timestamp);
		NVM_Transaction_Flash_Repair_RD(Transaction_Source_Type source, stream_id_type stream_id,
			unsigned int data_size_in_byte, LPA_type lpa, PPA_type ppa,
			SSD_Components::User_Request* related_user_IO_request, IO_Flow_Priority_Class::Priority priority_class, NVM::memory_content_type content,
			page_status_type read_sectors_bitmap, data_timestamp_type data_timestamp);
		NVM_Transaction_Flash_Repair_RD(Transaction_Source_Type source, stream_id_type stream_id,
			unsigned int data_size_in_byte, LPA_type lpa, PPA_type ppa,
			SSD_Components::User_Request* related_user_IO_request, NVM::memory_content_type content,
			page_status_type read_sectors_bitmap, data_timestamp_type data_timestamp);

		NVM_Transaction_Flash_RD *source_transaction_torepair; /* the target transaction to repair by reconstruction. */
		bool Is_Last_Repair_Transaction{false};
	};
}

#endif // !NVM_TRANSACTION_FLASH_RD_H
