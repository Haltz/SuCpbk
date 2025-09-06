#ifndef NETWORK_FLASH
#define NETWORK_FLASH

#include "../sim/Sim_Object.h"
#include "Device_Parameter_Set.h"

namespace SSD_Components
{
	class Flash_Network : public MQSimEngine::Sim_Object
	{
	public:
		Flash_Network(const sim_object_id_type& id);
		~Flash_Network();

		std::list<NVM_Transaction_Flash*> chip_wait_reads[16][16], chip_wait_writes[16][16];
		uint8_t link_status[16][16];
		bool is_host_to_chip_idle(int channel, int chip) {
			return true;
		}
		bool is_chip_to_chip_idle(int chnl_a, int chip_a, int chnl_b, int chip_b) {
			return true;
		}
	};
}

#endif // !NVM_PHY_BASE
