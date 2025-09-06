import xml.etree.ElementTree as ET
import os
import subprocess
import threading


class TraceRunner:
    def __init__(
        self,
        trace_path: str,
        output_dir: str,
        run_tag: str,
        Sector512B_Transfer_Latency: int,
        Use_Copyback_for_GC: bool,
        intensiveness: int,
        RLV_SIMP_TC: bool = False,
        RLVRAIDLayout: bool = False,
        AsyncIMP: bool = False,
        QuickTransfer: bool = False,
        TraceForamt: str = "MSRC",
        SchedulerForRequestAlignment = False,
        Block_No_Per_Plane = 512,
        GC_Ignore_Transfer = 0,
        Copyback_Threshold = 0,
        Use_Cache_Ondie = 0,
    ):
        self.trace_path = trace_path
        self.output_dir = output_dir
        if not os.path.exists(self.output_dir):
            subprocess.call(["mkdir", self.output_dir])
        self.intensiveness = intensiveness
        self.RLV_SIMP_TC = (
            RLV_SIMP_TC  # Read Latency Variation Aware SIMP Transaction Combination.
        )
        self.RLVRAIDLayout = RLVRAIDLayout  # Read Latency Variation RAID Layout.
        self.QuickTransfer = QuickTransfer
        self.tag = run_tag
        self.output_dir_with_tag = (
            os.path.join(self.output_dir, self.trace_path.split("/")[-1].split(".")[0])
            + "_"
            + run_tag
        )
        self.AIMP = AsyncIMP
        self.TraceForamt = TraceForamt
        self.SchedulerForRequestAlignment = SchedulerForRequestAlignment
        self.Block_No_Per_Plane = Block_No_Per_Plane
        if self.trace_path.find("LUN") != -1:
            self.TraceForamt = "SYSTOR"
        elif self.trace_path.find("aliblock") != -1:
            self.TraceForamt = "ALIBLOCK"
        elif self.trace_path.find("2018-10") != -1:
            self.TraceForamt = "Tencent"
        self.Sector512B_Transfer_Latency = Sector512B_Transfer_Latency
        self.Use_Copyback_for_GC = Use_Copyback_for_GC
        self.GC_Ignore_Transfer = GC_Ignore_Transfer
        self.Copyback_Threshold = Copyback_Threshold
        self.Use_Cache_Ondie = Use_Cache_Ondie

    def run(self, synthetic):
        workloadxml = "./evaluation/dev/workload.xml" if not synthetic else "./evaluation/dev/workload_synthetic.xml"
        tree = ET.parse(workloadxml)
        ssd_tree = ET.parse("./evaluation/dev/ssdconfig.xml")
        root = tree.getroot()
        ssd_root = ssd_tree.getroot()

        for scenario in root:
            if scenario.tag == "IO_Scenario":
                for flow in scenario:
                    if flow.tag == "IO_Flow_Parameter_Set_Trace_Based":
                        for attr in flow:
                            if attr.tag == "File_Path":
                                attr.text = self.trace_path
                            if attr.tag == "IntensivenessFactor":
                                attr.text = str(self.intensiveness)
                            if attr.tag == "TraceFormat":
                                attr.text = str(self.TraceForamt)

        for device_param in ssd_root:
            if device_param.tag == "Device_Parameter_Set":
                for attr in device_param:
                    if attr.tag == "IRA_Command_Combination":
                        attr.text = str(1) if self.RLV_SIMP_TC else str(0)
                    if attr.tag == "RLVRAIDLayout":
                        attr.text = str(1) if self.RLVRAIDLayout else str(0)
                    if attr.tag == "AsyncIMP":
                        attr.text = str(1) if self.AIMP else str(0)
                    if attr.tag == "QuickTransfer":
                        attr.text = str(1) if self.QuickTransfer else str(0)
                    if attr.tag == "SchedulerForRequestAlignment":
                        attr.text = str(1) if self.SchedulerForRequestAlignment else str(0)
                    if attr.tag == "Sector512B_Transfer_Latency":
                        attr.text = str(self.Sector512B_Transfer_Latency)
                    if attr.tag == "Use_Copyback_for_GC":
                        attr.text = str(self.Use_Copyback_for_GC)
                    if attr.tag == "GC_Ignore_Transfer":
                        attr.text = str(self.GC_Ignore_Transfer)
                    if attr.tag == "Copyback_Threshold":
                        attr.text = str(self.Copyback_Threshold)
                    if attr.tag == "Use_Cache_Ondie":
                        attr.text = str(self.Use_Cache_Ondie)

                    if attr.tag == "Flash_Parameter_Set":
                        for fps_attr in attr:
                            if fps_attr.tag == "Block_No_Per_Plane":
                                fps_attr.text = str(self.Block_No_Per_Plane)

        if not os.path.exists(self.output_dir_with_tag):
            subprocess.call(["mkdir", self.output_dir_with_tag])

        workload_xml_path = os.path.join(self.output_dir_with_tag, "workload.xml")
        ssd_xml_path = os.path.join(self.output_dir_with_tag, "ssdconfig.xml")

        tree.write(workload_xml_path)
        ssd_tree.write(ssd_xml_path)

        command = [
            "/home/huangdong/haltz/MQSim/MQSim",
            "-i",
            ssd_xml_path,
            "-w",
            workload_xml_path,
        ]
        command_output = subprocess.call(
            command, stdout=open(self.output_dir_with_tag + "/log", "w")
        )
        print(self.trace_path.split('/')[-1], self.tag, "completed.")
