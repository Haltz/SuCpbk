#ifndef ONFI_CHANNEL_NVDDR2_H
#define ONFI_CHANNEL_NVDDR2_H

#include "../nvm_chip/flash_memory/FlashTypes.h"
#include "ONFI_Channel_Base.h"

// #define NVDDR2DataInTransferTime(X,Y) (X * Device_Parameter_Set::Sector512B_Transfer_Latency / 512)
// #define NVDDR2DataOutTransferTime(X,Y) (X * Device_Parameter_Set::Sector512B_Transfer_Latency / 512)

namespace SSD_Components
{
	#define MAX_PLANES (16)

	sim_time_type NVDDR2DataInTransferTime(unsigned int bytes);
	sim_time_type NVDDR2DataOutTransferTime(unsigned int bytes);
	class ONFI_Channel_NVDDR2 : public ONFI_Channel_Base
	{
	public:
		ONFI_Channel_NVDDR2(flash_channel_ID_type channelID, unsigned int chipCount, unsigned int dieCount, unsigned int planeCount, NVM::FlashMemory::Flash_Chip** flashChips, unsigned int ChannelWidth,
			sim_time_type t_DBSY = 500, sim_time_type t_CS = 20, sim_time_type t_RR = 20,
			sim_time_type t_WB = 100, sim_time_type t_WC = 25, sim_time_type t_ADL = 70, sim_time_type t_CALS = 15,
			sim_time_type t_DQSRE = 15, sim_time_type t_RPRE = 15, sim_time_type t_RHW = 100, sim_time_type t_CCS = 300,
			sim_time_type t_WPST = 6, sim_time_type t_WPSTH = 15);


		sim_time_type ReadCommandTime_[MAX_PLANES + 1]{0};//Read command transfer time for different number of planes
		sim_time_type ReadDataOutSetupTime_, ReadDataOutSetupTime_TwoPlane_, ReadDataOutSetupTime_ThreePlane_, ReadDataOutSetupTime_FourPlane_;

		sim_time_type ProgramCommandTime_[MAX_PLANES + 1]{0};//Program command transfer time for different number of planes
		sim_time_type ProgramSuspendCommandTime_;

		sim_time_type EraseCommandTime_[MAX_PLANES + 1]{0};
		sim_time_type EraseSuspendCommandTime_;

		sim_time_type ReadCommandTime(unsigned int n) {
			// assert(n <= 8);
			return ReadCommandTime_[std::min(n, planeCount)];
		}

		sim_time_type ProgramCommandTime(unsigned int n) {
			// assert(n <= 8);
			return ProgramCommandTime_[std::min(n, planeCount)];
		}

		sim_time_type EraseCommandTime(unsigned int n) {
			// assert(n <= 8);
			return EraseCommandTime_[std::min(n, planeCount)];
		}

		sim_time_type ProgramSuspendCommandTime() {
			return ProgramSuspendCommandTime_;
		}

		sim_time_type EraseSuspendCommandTime() {
			return EraseSuspendCommandTime_;
		}

		unsigned int ChannelWidth; //channel width in bytes
	private:
		//Data input/ouput timing parameters related to bus frequency
		sim_time_type t_RC; //Average RE cycle time, e.g. 6ns
		sim_time_type t_DSC; //Average DQS cycle time, e.g. 6ns

		//flash timing parameters
		sim_time_type t_DBSY; //Dummy busy time, e.g. 500ns
	
		//ONFI NVDDR2 command and address protocol timing parameters
		sim_time_type t_CS; //CE setup, e.g. 20ns
		sim_time_type t_RR; //Ready to data output, e.g. 20ns
		sim_time_type t_WB; //CLK HIGH to R/B LOW, e.g. 100ns
		sim_time_type t_WC; //WE cycle time, e.g. 25ns
		sim_time_type t_ADL; //ALE to data loading time, e.g. 70ns
		sim_time_type t_CALS; //ALE, CLE setup with ODT disabled, e.g. 15
		
		//ONFI NVDDR2 data output protocol timing paramters
		sim_time_type t_DQSRE; //Access window of DQS from RE, e.g. 15ns
		sim_time_type t_RPRE; //Read preamble, e.g. 15ns
		sim_time_type t_RHW; //Data output to command, address, or data input, 100ns
		sim_time_type t_CCS; //Change column setup time to data in/out or next command, 300ns
		
		//ONFI NVDDR2 data input protocol timing paramters
		sim_time_type t_WPST; //DQS write postamble, e.g. 6ns
		sim_time_type t_WPSTH; //DQS write postamble hold time, e.g. 15ns
	};
}

#endif // !ONFI_CHANNEL_NVDDR2_H
