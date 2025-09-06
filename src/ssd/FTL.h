#ifndef FTL_H
#define FTL_H

#include "../sim/Sim_Reporter.h"
#include "../utils/RandomGenerator.h"
#include "NVM_Firmware.h"
#include "TSU_Base.h"
#include "Address_Mapping_Unit_Base.h"
#include "Flash_Block_Manager_Base.h"
#include "GC_and_WL_Unit_Base.h"
#include "NVM_PHY_ONFI.h"
#include "Stats.h"

namespace SSD_Components
{
	enum class SimulationMode { STANDALONE, FULL_SYSTEM };

	class Flash_Block_Manager_Base;
	class Address_Mapping_Unit_Base;
	class GC_and_WL_Unit_Base;
	class TSU_Base;

	class RAIN_Group
	{
		public:
			struct Plane_Identifier
			{
				int channel_id, chip_id, die_id, plane_id;
				bool operator==(Plane_Identifier const& rhs) const { return channel_id == rhs.channel_id && chip_id == rhs.chip_id && die_id == rhs.die_id && plane_id == rhs.plane_id; }

				std::string toString() {
					return std::to_string(channel_id) + "," + std::to_string(chip_id) + "," + std::to_string(die_id) + "," + std::to_string(plane_id);
				}
			};

			RAIN_Group(int stripe_size, int stripe_count, int channel_no, int chip_no_per_channel, int die_no_per_chip, int plane_no_per_die) :
				stripe_size(stripe_size), stripe_count(stripe_count), channel_no(channel_no), chip_no_per_channel(chip_no_per_channel), die_no_per_chip(die_no_per_chip), plane_no_per_die(plane_no_per_die)
			{
			}

			void Insert_Plane(int channel_id, int chip_id, int die_id, int plane_id)
			{
				plane_vector.push_back({channel_id, chip_id, die_id, plane_id});
			}


			std::vector<RAIN_Group::Plane_Identifier> plane_vector;
			int stripe_size, stripe_count, channel_no, chip_no_per_channel, die_no_per_chip, plane_no_per_die;
			int ongoing_reconstruct_pages = 0;
		private:
	};

	class FTL : public NVM_Firmware
	{
	public:
		FTL(const sim_object_id_type& id, Data_Cache_Manager_Base* data_cache, 
			unsigned int channel_no, unsigned int chip_no_per_channel, unsigned int die_no_per_chip, unsigned int plane_no_per_die, 
			unsigned int block_no_per_plane, unsigned int page_no_per_block, unsigned int page_size_in_sectors, 
			sim_time_type avg_flash_read_latency, sim_time_type avg_flash_program_latency, double over_provisioning_ratio, unsigned int max_allowed_block_erase_count, int seed);
		~FTL();
		void Perform_precondition(std::vector<Utils::Workload_Statistics*> workload_stats);
		void Fill_device();
		void Validate_simulation_config();
		void Start_simulation();
		void Execute_simulator_event(MQSimEngine::Sim_Event*);
		LPA_type Convert_host_logical_address_to_device_address(LHA_type lha);
		Address_Mapping_Unit_Base* Address_Mapping_Unit;
		Flash_Block_Manager_Base* BlockManager;
		GC_and_WL_Unit_Base* GC_and_WL_Unit;
		TSU_Base * TSU;
		NVM_PHY_ONFI* PHY;
		void Report_results_in_XML(std::string name_prefix, Utils::XmlWriter& xmlwriter);
		void Warmup_Traces(stream_id_type stream_id, std::list<LPA_type>* lpas);

		int RAIN_Stripe_Size() { return stripe_size; }
		int RAIN_Superpage_Size() { return channel_no * chip_no_per_channel * die_no_per_chip * plane_no_per_die; }
		bool is_parity_page_addr_in_RAIN_group(const NVM::FlashMemory::Physical_Page_Address &addr);
		bool Is_Last_Data_Page_In_RAIN_Group(const NVM::FlashMemory::Physical_Page_Address &addr);
		void RAID_Group_ID_Offset(const NVM::FlashMemory::Physical_Page_Address &addr);
		void rotate_address(NVM::FlashMemory::Physical_Page_Address &addr);
		std::vector<RAIN_Group> RAIN_Group_Instances;
		int PlaneID_To_RAIN_GroupID[8][16][1][16];
		int PlaneID_ID_In_RAIN_Group[8][16][1][16];
		bool RAID_LAYOUT[128][128]; // Data Page is 0, Parity Page is 1.
		bool RAID_LAST_DPAGE[128][128]; // Only the last data page in a stripe/QC-stripe is 1.

	private:
		unsigned int channel_no, chip_no_per_channel, die_no_per_chip, plane_no_per_die;
		unsigned int block_no_per_plane, page_no_per_block, page_size_in_sectors, subpage_size_in_sectors;
		unsigned int max_allowed_block_erase_count;
		int preconditioning_seed;
		Utils::RandomGenerator random_generator;
		double over_provisioning_ratio;
		sim_time_type avg_flash_read_latency;
		sim_time_type avg_flash_program_latency;

		// RAIN configuration.
		const int stripe_size = 32; // unit of stripe size is page. Stripe size should not be larger than a super-page size.
	};
}

#endif // !FTL_H
