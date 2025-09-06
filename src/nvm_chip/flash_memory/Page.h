#ifndef PAGE_H
#define PAGE_H

#include "FlashTypes.h"
#define MAX_SUBPAGE (4)
namespace NVM
{
	namespace FlashMemory
	{
		
		struct PageMetadata
		{
			//page_status_type Status;
			LPA_type LPA;
			uint8_t copyback_times{0};
		};

		class Page {
		public:
			Page()
			{
				//Metadata.Status = FREE_PAGE;
				for (unsigned int i = 0; i < MAX_SUBPAGE; i++) {
					Metadata[i].LPA = NO_LPA;
				}
				//Metadata.SourceStreamID = NO_STREAM;
			};
			
			PageMetadata Metadata[MAX_SUBPAGE];

			void Write_metadata(const PageMetadata& metadata, flash_subpage_ID_type subpage_id)
			{
				if (__glibc_unlikely(metadata.LPA == NO_LPA)) {
					std::cout << metadata.LPA << " " << NO_LPA << std::endl;
					PRINT_ERROR("Write EMPTY Metadata!")
				}
				this->Metadata[subpage_id].LPA = metadata.LPA;
				this->Metadata[subpage_id].copyback_times = metadata.copyback_times;
			}
			
			void Read_metadata(PageMetadata& metadata,flash_subpage_ID_type subpage_id)
			{
				if (__glibc_unlikely(this->Metadata[subpage_id].LPA == NO_LPA)) {
					// There can be such a case:
					// Under urgent GC, controller prioritize GC read/write/erase over other requests. However, there is a case that a write is actually a update, which requires a read transaction to read the old data. This read transaction is submitted when the block is is not erased, but is executed when the block is erased. So the read transaction reads the empty metadata.
					// FIXME: hence, we dont check EMPTY Metadata for now.
					// PRINT_ERROR("EMPTY Metadata when reading!")
				}
				metadata.LPA = this->Metadata[subpage_id].LPA;
				metadata.copyback_times = this->Metadata[subpage_id].copyback_times;
			}
		};
	}
}

#endif // !PAGE_H
