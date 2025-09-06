#ifndef FLASH_TRANSACTION_QUEUE_H
#define FLASH_TRANSACTION_QUEUE_H

#include <list>
#include <string>
#include <boost/intrusive/list_hook.hpp>
#include <boost/intrusive/list.hpp>
#include "NVM_Transaction_Flash.h"
#include "Queue_Probe.h"
#include "../sim/Sim_Reporter.h"

namespace SSD_Components
{
	class FTQElement : public boost::intrusive::list_base_hook<>
	{
	public:
		FTQElement(NVM_Transaction_Flash* transaction) {
			transaction_ = transaction;
		};

		NVM_Transaction_Flash* transaction_{nullptr};
		bool operator==(const FTQElement& other) const {
            return transaction_ == other.transaction_;
        }
	};

	typedef boost::intrusive::list<FTQElement> FTQElementList;
	class Flash_Transaction_Queue : public FTQElementList, public MQSimEngine::Sim_Reporter
	{
	public:
		Flash_Transaction_Queue();
		Flash_Transaction_Queue(std::string id);
		void Set_id(std::string id);
		std::string Get_id();
		void UpdateTransactionStatisticForMPWB(NVM_Transaction_Flash* const& transaction);
		void push_back(NVM_Transaction_Flash* const&);
		void push_front(NVM_Transaction_Flash* const&);
		FTQElementList::iterator insert(FTQElementList::iterator position, NVM_Transaction_Flash* const& transaction);
		void remove(NVM_Transaction_Flash* const& transaction);
		void remove(FTQElementList::iterator const& itr_pos);
		void pop_front();
		void Report_results_in_XML(std::string name_prefix, Utils::XmlWriter& xmlwriter);
	private:
		std::string id;
		Queue_Probe RequestQueueProbe;
		std::unordered_map<NVM_Transaction_Flash*, FTQElement*> list_map;
	};
}

#endif // !FLASH_TRANSACTION_QUEUE_H
