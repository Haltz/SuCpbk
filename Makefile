CC        := g++-13
LD        := g++-13
CC_FLAGS := -std=c++2a -O3 -g
LD_FLAGS := -L/usr/lib

MODULES   := exec host nvm_chip nvm_chip/flash_memory sim ssd utils
SRC_DIR   := $(addprefix src/,$(MODULES)) src
BUILD_DIR := $(addprefix build/,$(MODULES)) build

SRC       := $(foreach sdir,$(SRC_DIR),$(wildcard $(sdir)/*.cpp))
SRC       := src/main.cpp $(SRC)
OBJ       := $(patsubst src/%.cpp,build/%.o,$(SRC))
INCLUDES  := $(addprefix -I,$(SRC_DIR))

vpath %.cpp $(SRC_DIR)

define make-goal
$1/%.o: %.cpp
	$(CC) $(CC_FLAGS) $(LD_FLAGS) $(INCLUDES) -c $$< -o $$@
endef

.PHONY: all checkdirs clean

all: checkdirs MQSim

MQSim: $(OBJ)
	$(LD) build/main.o build/exec/Host_Parameter_Set.o build/exec/SSD_Device.o build/exec/Host_System.o build/exec/Device_Parameter_Set.o build/exec/Flash_Parameter_Set.o build/exec/Execution_Parameter_Set.o build/exec/IO_Flow_Parameter_Set.o build/host/PCIe_Switch.o build/host/IO_Flow_Synthetic.o build/host/IO_Flow_Base.o build/host/PCIe_Link.o build/host/IO_Flow_Trace_Based.o build/host/SATA_HBA.o build/host/PCIe_Root_Complex.o build/nvm_chip/flash_memory/Flash_Chip.o build/nvm_chip/flash_memory/Die.o build/nvm_chip/flash_memory/Plane.o build/nvm_chip/flash_memory/Block.o build/nvm_chip/flash_memory/Physical_Page_Address.o build/sim/Engine.o build/sim/EventTree.o build/ssd/TSU_Priority_OutOfOrder.o build/ssd/Stats.o build/ssd/NVM_PHY_Base.o build/ssd/NVM_Transaction_Flash_ER.o build/ssd/TSU_FLIN.o build/ssd/Flash_Block_Manager.o build/ssd/Host_Interface_SATA.o build/ssd/User_Request.o build/ssd/Host_Interface_Base.o build/ssd/Address_Mapping_Unit_Hybrid.o build/ssd/FTL.o build/ssd/NVM_Transaction_Flash_WR.o build/ssd/Flash_Block_Manager_Base.o build/ssd/Address_Mapping_Unit_Base.o build/ssd/Queue_Probe.o build/ssd/Address_Mapping_Unit_Page_Level.o build/ssd/NVM_Firmware.o build/ssd/ONFI_Channel_NVDDR2.o build/ssd/Data_Cache_Manager_Flash_Simple.o build/ssd/ONFI_Channel_Base.o build/ssd/NVM_Transaction_Flash_RD.o build/ssd/Data_Cache_Manager_Flash_Advanced.o build/ssd/TSU_Base.o build/ssd/GC_and_WL_Unit_Base.o build/ssd/TSU_OutofOrder.o build/ssd/NVM_PHY_ONFI.o build/ssd/Address_Mapping_Unit_Superblock.o build/ssd/Data_Cache_Manager_Base.o build/ssd/NVM_PHY_ONFI_NVDDR2.o build/ssd/GC_and_WL_Unit_Page_Level.o build/ssd/Data_Cache_Flash.o build/ssd/NVM_Transaction_Flash.o build/ssd/Host_Interface_NVMe.o build/ssd/Flash_Transaction_Queue.o build/utils/Helper_Functions.o build/utils/XMLWriter.o build/utils/RandomGenerator.o build/utils/CMRRandomGenerator.o build/utils/StringTools.o build/utils/Logical_Address_Partitioning_Unit.o -o $@ $(LD_FLAGS) $(CC_FLAGS)

checkdirs: $(BUILD_DIR)

$(BUILD_DIR):
	mkdir -p $@

clean:
	rm -rf $(BUILD_DIR)
	rm -f MQSim

$(foreach bdir,$(BUILD_DIR),$(eval $(call make-goal,$(bdir))))
