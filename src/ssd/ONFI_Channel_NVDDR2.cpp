#include "ONFI_Channel_NVDDR2.h"
#include "Device_Parameter_Set.h"

namespace SSD_Components
{
	ONFI_Channel_NVDDR2::ONFI_Channel_NVDDR2(flash_channel_ID_type channelID, unsigned int chipCount, unsigned int dieCount, unsigned int planeCount, NVM::FlashMemory::Flash_Chip** flashChips, unsigned int ChannelWidth,
		sim_time_type t_DBSY, sim_time_type t_CS, sim_time_type t_RR,
		sim_time_type t_WB, sim_time_type t_WC, sim_time_type t_ADL, sim_time_type t_CALS,
		sim_time_type t_DQSRE, sim_time_type t_RPRE, sim_time_type t_RHW, sim_time_type t_CCS,
		sim_time_type t_WPST, sim_time_type t_WPSTH)
		: ONFI_Channel_Base(channelID, chipCount, dieCount, planeCount, flashChips, ONFI_Protocol::NVDDR2),
		ChannelWidth(ChannelWidth), t_DSC(t_DSC), t_DBSY(t_DBSY), t_CS(t_CS), t_RR(t_RR), t_WB(t_WB), t_WC(t_WC), t_ADL(t_ADL),
		t_CALS(t_CALS), t_DQSRE(t_DQSRE), t_RPRE(t_RPRE), t_RHW(t_RHW), t_CCS(t_CCS), t_WPST(t_WPST), t_WPSTH(t_WPSTH)
	{
		ReadCommandTime_[0] = 0;
		for (int i = 1; i < planeCount; i++) {
			ReadCommandTime_[i] = t_CS + t_WC * 6 + t_WB + t_RR + (t_DBSY + 6 * t_WC) * (i - 1);
		}
		ReadDataOutSetupTime_ = t_RPRE + t_DQSRE;
		ReadDataOutSetupTime_TwoPlane_ = t_RPRE + t_DQSRE + t_RHW + 6 * t_WC + t_CCS + t_RPRE + t_DQSRE;
		ReadDataOutSetupTime_ThreePlane_ = t_RPRE + t_DQSRE + t_RHW + 6 * t_WC + t_CCS + t_RPRE + t_DQSRE + t_RHW + 6 * t_WC + t_CCS + t_RPRE + t_DQSRE;
		ReadDataOutSetupTime_FourPlane_ = t_RPRE + t_DQSRE + t_RHW + 6 * t_WC + t_CCS + t_RPRE + t_DQSRE + t_RHW + 6 * t_WC + t_CCS + t_RPRE + t_DQSRE + t_RHW + 6 * t_WC + t_CCS + t_RPRE + t_DQSRE;

		ProgramCommandTime_[0] = 0;
		for (int i = 1; i < planeCount; i++) {
			ProgramCommandTime_[i] = t_CS + t_WC * 6 + t_ADL + t_WPST + t_WPSTH + t_WB + ((t_WC * 5 + t_ADL + t_WPST + t_CALS + t_WB) + t_DBSY) * (i - 1);
		}

		EraseCommandTime_[0] = 0;
		for (int i = 1; i < planeCount; i++) {
			EraseCommandTime_[i] = t_CS + t_WC * 4 + t_WB + (t_DBSY + t_WC * 4 + t_WB) * (i - 1);
		}
		EraseSuspendCommandTime_ = t_CS + t_WC * 3;
	}

	sim_time_type NVDDR2DataInTransferTime(unsigned int bytes) {
		return bytes * Device_Parameter_Set::Sector512B_Transfer_Latency / 512.0;
	}
	sim_time_type NVDDR2DataOutTransferTime(unsigned int bytes) {
		return bytes * Device_Parameter_Set::Sector512B_Transfer_Latency / 512.0;
	}

}
