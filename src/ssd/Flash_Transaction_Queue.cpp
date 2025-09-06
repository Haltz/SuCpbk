#include "Flash_Transaction_Queue.h"

namespace SSD_Components
{
	Flash_Transaction_Queue::Flash_Transaction_Queue() {}

	Flash_Transaction_Queue::Flash_Transaction_Queue(std::string id) : id(id)
	{
	}

	void Flash_Transaction_Queue::Set_id(std::string id)
	{
		this->id = id;
	}

	std::string Flash_Transaction_Queue::Get_id()
	{
		return id;
	}

	void Flash_Transaction_Queue::UpdateTransactionStatisticForMPWB(NVM_Transaction_Flash* const& transaction)
	{
		RequestQueueProbe.EnqueueRequest(transaction);
		RequestQueueProbe.DequeueRequest(transaction);
	}

	void Flash_Transaction_Queue::push_back(NVM_Transaction_Flash* const& transaction)
	{
		RequestQueueProbe.EnqueueRequest(transaction);
		list_map[transaction] = new FTQElement(transaction);
		return FTQElementList::push_back(*list_map[transaction]);
	}

	void Flash_Transaction_Queue::push_front(NVM_Transaction_Flash* const& transaction)
	{
		RequestQueueProbe.EnqueueRequest(transaction);
		list_map[transaction] = new FTQElement(transaction);
		return FTQElementList::push_front(*list_map[transaction]);
	}

	FTQElementList::iterator Flash_Transaction_Queue::insert(FTQElementList::iterator position, NVM_Transaction_Flash* const& transaction)
	{
		RequestQueueProbe.EnqueueRequest(transaction);
		list_map[transaction] = new FTQElement(transaction);
		return FTQElementList::insert(position, *list_map[transaction]);
	}

	void Flash_Transaction_Queue::remove(NVM_Transaction_Flash* const& transaction)
	{
		RequestQueueProbe.DequeueRequest(transaction);
		FTQElementList::remove(*list_map[transaction]);
		auto todel = list_map[transaction];
		list_map.erase(transaction);
		delete todel;
	}

	void Flash_Transaction_Queue::remove(FTQElementList::iterator const& itr_pos)
	{
		RequestQueueProbe.DequeueRequest((*itr_pos).transaction_);
		auto todel = &(*itr_pos);
		FTQElementList::remove(*itr_pos);
		list_map.erase((*itr_pos).transaction_);
		delete todel;
	}

	void Flash_Transaction_Queue::pop_front()
	{
		RequestQueueProbe.DequeueRequest(this->front().transaction_);
		auto todel = &this->front();
		list_map.erase(this->front().transaction_);
		FTQElementList::pop_front();
		delete todel;
	}

	void Flash_Transaction_Queue::Report_results_in_XML(std::string name_prefix, Utils::XmlWriter& xmlwriter)
	{
		std::string tmp = name_prefix;
		xmlwriter.Write_start_element_tag(tmp);

		std::string attr = "Name";
		std::string val = id;
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "No_Of_Transactions_Enqueued";
		val = std::to_string(RequestQueueProbe.NRequests());
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "No_Of_Transactions_Dequeued";
		val = std::to_string(RequestQueueProbe.NDepartures());
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Avg_Queue_Length";
		val = std::to_string(RequestQueueProbe.AvgQueueLength());
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Max_Queue_Length";
		val = std::to_string(RequestQueueProbe.MaxQueueLength());
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "STDev_Queue_Length";
		val = std::to_string(RequestQueueProbe.STDevQueueLength());
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Avg_Transaction_Waiting_Time";
		val = std::to_string(RequestQueueProbe.AvgWaitingTime());
		xmlwriter.Write_attribute_string_inline(attr, val);

		attr = "Max_Transaction_Waiting_Time";
		val = std::to_string(RequestQueueProbe.MaxWaitingTime());
		xmlwriter.Write_attribute_string_inline(attr, val);

		xmlwriter.Write_end_element_tag();
	}
}
