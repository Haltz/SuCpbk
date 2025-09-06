#ifndef GC_AND_WL_UNIT_PAGE_LEVEL_H
#define GC_AND_WL_UNIT_PAGE_LEVEL_H

#include "GC_and_WL_Unit_Base.h"
#include "NVM_PHY_ONFI.h"
#include "../utils/RandomGenerator.h"
#include <queue>


namespace SSD_Components
{
	/* FIXME: BUGs when set MAX_ONGOING_SUPERBLOCKS_IN_RECLAIM > 1 */
	#define MAX_ONGOING_SUPERBLOCKS_IN_RECLAIM (1)

    class MROW_Copyback_GC_Attrs {
    public:
        MROW_Copyback_GC_Attrs(int channel_count, int chip_no_per_channel, int die_no_per_chip, int plane_no_per_die, int nsubpages) {
            this->channel_count = channel_count;
            this->chip_no_per_channel = chip_no_per_channel;
            this->die_no_per_chip = die_no_per_chip;
            this->plane_no_per_die = plane_no_per_die;

            gc_erase_trs = new NVM_Transaction_Flash_ER ****[channel_count];
            slots = new std::list<std::pair<NVM::FlashMemory::Physical_Page_Address, uint8_t>> ****[channel_count];
            for (int ch = 0; ch < channel_count; ch++) {
                gc_erase_trs[ch] = new NVM_Transaction_Flash_ER ***[chip_no_per_channel];
                slots[ch] = new std::list<std::pair<NVM::FlashMemory::Physical_Page_Address, uint8_t>> ***[chip_no_per_channel];
                for (int c = 0; c < chip_no_per_channel; c++) {
                    gc_erase_trs[ch][c] = new NVM_Transaction_Flash_ER **[die_no_per_chip];
                    slots[ch][c] = new std::list<std::pair<NVM::FlashMemory::Physical_Page_Address, uint8_t>> **[die_no_per_chip];
                    for (int d = 0; d < die_no_per_chip; d++) {
                        gc_erase_trs[ch][c][d] = new NVM_Transaction_Flash_ER *[plane_no_per_die];
                        slots[ch][c][d] = new std::list<std::pair<NVM::FlashMemory::Physical_Page_Address, uint8_t>> *[plane_no_per_die];
                        for (int p = 0; p < plane_no_per_die; p++) {
                            gc_erase_trs[ch][c][d][p] = NULL;
                            // max valid pages is subpages per page
                            slots[ch][c][d][p] = new std::list<std::pair<NVM::FlashMemory::Physical_Page_Address, uint8_t>>[(1ULL << nsubpages)];
                            for (int subpage_id = 0; subpage_id <= nsubpages; subpage_id++) {
                                slots[ch][c][d][p][subpage_id] = std::list<std::pair<NVM::FlashMemory::Physical_Page_Address, uint8_t>>();
                            }
                        }
                    }
                }
            }

            // memset(mrow_matches, 0, sizeof(mrow_matches));
        }
        ~MROW_Copyback_GC_Attrs() {
            for (int ch = 0; ch < channel_count; ch++) {
                for (int c = 0; c < chip_no_per_channel; c++) {
                    for (int d = 0; d < die_no_per_chip; d++) {
                        for (int p = 0; p < plane_no_per_die; p++) {
                            if (gc_erase_trs[ch][c][d][p] != NULL) {
                                delete gc_erase_trs[ch][c][d][p];
                                delete[] slots[ch][c][d][p];
                            }
                        }
                        delete[] slots[ch][c][d];
                        delete[] gc_erase_trs[ch][c][d];
                    }
                    delete[] slots[ch][c];
                    delete[] gc_erase_trs[ch][c];
                }
                delete[] slots[ch];
                delete[] gc_erase_trs[ch];
            }
            delete[] slots;
            delete[] gc_erase_trs;
        }
        NVM_Transaction_Flash_ER *****gc_erase_trs;
        std::list<std::pair<NVM::FlashMemory::Physical_Page_Address, uint8_t>> *****slots;
        int channel_count, chip_no_per_channel, die_no_per_chip, plane_no_per_die;
        int cant_chip_use_mrow_copyback[8][16][1];
        int plane_copyback_writes_counter[8][16][1][16];
        bool is_gc_erase_submitted[8][16][1][16];
        int num_gc_superpages;
        SuperblockBookKeepingType *gc_candidate_sbke;
        std::list<std::pair<uint64_t, NVM::FlashMemory::Physical_Page_Address>> mrow_readout_transactions[8][16][1][16];
    };

    class GC_and_WL_Unit_Page_Level : public GC_and_WL_Unit_Base
	{
	public:
		GC_and_WL_Unit_Page_Level(const sim_object_id_type& id,
			Address_Mapping_Unit_Base* address_mapping_unit, Flash_Block_Manager_Base* block_manager, TSU_Base* tsu, NVM_PHY_ONFI* flash_controller,
			GC_Block_Selection_Policy_Type block_selection_policy, double gc_threshold, bool preemptible_gc_enabled, double gc_hard_threshold,
			unsigned int channel_count, unsigned int chip_no_per_channel, unsigned int die_no_per_chip, unsigned int plane_no_per_die,
			unsigned int block_no_per_plane, unsigned int page_no_per_block, unsigned int sectors_per_page, 
			bool use_copyback, double rho, unsigned int max_ongoing_gc_reqs_per_plane = 10, 
			bool dynamic_wearleveling_enabled = true, bool static_wearleveling_enabled = true, unsigned int static_wearleveling_threshold = 100, int seed = 432);
		~GC_and_WL_Unit_Page_Level();
		/*This function is used for implementing preemptible GC execution. If for a flash chip the free block
		* pool becomes close to empty, then the GC requests for that flash chip should be prioritized and
		* GC should go on in non-preemptible mode.*/
		bool GC_is_in_urgent_mode(const NVM::FlashMemory::Flash_Chip*);

		void Static_Check_GC_Required(const unsigned int free_block_pool_size, const NVM::FlashMemory::Physical_Page_Address& plane_address);
		void Superblock_Check_GC_Required();
		void Superblock_Check_Copyback_GC_Required();
		void Superblock_Check_Normal_GC_Required();

		void DoGC_To_Warmup(SSD_Components::AddressMappingDomain **);
		void DoGC_To_Warmup_Copyback(SSD_Components::AddressMappingDomain **);
        bool Can_Do_Copyback(std::vector<std::pair<int, int>> &res_match, NVM::FlashMemory::Physical_Page_Address addr);

		bool Consume_token();
		bool Produce_token();

		void MROW_Copyback_GC_Impl(NVM_Transaction_Flash* transaction, bool trigger_gc) override;
        void Handle_Metadata_Read() {
            assert(gc_metadata_page_reads > 0);
            gc_metadata_page_reads--;
            if (gc_metadata_page_reads == 0) {
                Superblock_Check_Copyback_GC_Required();
            }
        }
	private:
		SuperblockBookKeepingType *victim_gc_superblock{nullptr};

		MROW_Copyback_GC_Attrs *mrow_copyback_gc_attrs;
        int gc_metadata_page_reads = 0;
	};
}
#endif // !GC_AND_WL_UNIT_PAGE_LEVEL_H
