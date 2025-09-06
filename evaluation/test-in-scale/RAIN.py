from typing import Dict
import xml.etree.ElementTree as ET
import glob
import threading
import subprocess
import os
from matplotlib.container import BarContainer
import matplotlib.pyplot as plt
import numpy as np
from matplotlib.ticker import FuncFormatter

# If font is not found: rm ~/.cache/matplotlib -rf
plt.rcParams["font.sans-serif"] = "Calisto MT"
plt.rc("axes", unicode_minus=False)
useSOML = 0  # number of SOML subpage for a full page.
cdf_start_probability = 0.90
CompareAvgRead = True
intensiveness_factor_list: list = []

labels = [
    "_NoLITA_NoRAIN",
    "_NoLITA_RAIN",
]

labelsStr = [
    "Baseline",
    "RAIN",
]

def geometric_mean(nums):
    """Calculate the geometric mean of a list of numbers."""
    product = 1
    for num in nums:
        product *= num
    return pow(product, 1 / len(nums))


def traceStrStrip(trace):
    return (
        "_".join(trace.split("_")[:-1])
        if trace.endswith("_IMP") or trace.endswith("_SOML")
        else trace
    )

def plot_cdf(cumulative_distributions: dict, figsavepath):
    for labelIdx, label in enumerate(labels):
        distribution = cumulative_distributions[label]
        distribution = [
            [float(val) for val in item.split(",")]
            for item in distribution.split(";")[:-1]
        ]
        x_values = [v[0] for v in distribution]
        y_values = [v[1] for v in distribution]

        first_loc_prob = 0
        for idx, item in enumerate(y_values):
            if item >= 0.95:
                first_loc_prob = idx
                break
        x_values = x_values[first_loc_prob:]
        y_values = y_values[first_loc_prob:]

        plt.plot(x_values, y_values, label=str(labelsStr[labelIdx]), linewidth=2)
        plt.xlabel("Tail Latency (ms)", position=(1, 0))
        plt.ylabel("Cumulative Probability")

    plt.gca().get_xaxis().set_major_formatter(
        FuncFormatter(lambda x, p: format(float(x / (1000 * 1000)), ","))
    )
    plt.legend(loc="upper center", bbox_to_anchor=(0.5, 1.25), ncol=3)
    plt.savefig(figsavepath, format="pdf", bbox_inches="tight")
    plt.clf()


def trace_cdf(logs_dir):
    traces_read_time_cdf_str = {}
    # search for all subdirectories
    for subdir in os.listdir(logs_dir):
        subdir_path = os.path.join(logs_dir, subdir)
        if os.path.isdir(subdir_path):
            # check if the workload_scenario_2.xml file exists
            xml_file = os.path.join(subdir_path, "workload_scenario_1.xml")
            if os.path.exists(xml_file):
                # parse the XML file
                tree = ET.parse(xml_file)
                root = tree.getroot()

                # extract desired values
                read_time_cdf = (
                    root.find("Host").find("Host.IO_Flow").find("Read_Latency_CDF").text
                )

                # labels: _IRA and _NoIRA
                for label in labels:
                    if subdir.endswith(label):
                        tracename = subdir[: -len(label)]
                        if tracename not in traces_read_time_cdf_str:
                            traces_read_time_cdf_str[tracename] = {}
                        traces_read_time_cdf_str[tracename][label] = read_time_cdf

    for trace in traces_read_time_cdf_str:
        if len(traces_read_time_cdf_str[trace]) != len(labels):
            continue
        plot_cdf(traces_read_time_cdf_str[trace], "./evaluation/" + trace + "_cdf.pdf")

    return


def run_trace(
    trace_path,
    NaiveCombination,
    IRA_Command_Combination,
    Out_Of_Order_Execution,
    LowPageFirst,
    ReverseCombination,
    UseRAIN,
    intensiveness_factor,
    logs_dir,
    logs_dir_postfix
):
    tree = ET.parse("/home/haltz/MQSim/evaluation/dev/workload.xml")
    ssd_tree = ET.parse("/home/haltz/MQSim/evaluation/dev/ssdconfig.xml")
    root = tree.getroot()
    ssd_root = ssd_tree.getroot()

    for scenario in root:
        if scenario.tag == "IO_Scenario":
            for flow in scenario:
                if flow.tag == "IO_Flow_Parameter_Set_Trace_Based":
                    for attr in flow:
                        if attr.tag == "File_Path":
                            attr.text = trace_path
                        if attr.tag == "IntensivenessFactor":
                            attr.text = str(intensiveness_factor)

    for device_param in ssd_root:
        if device_param.tag == "Device_Parameter_Set":
            for attr in device_param:
                if attr.tag == "IRA_Command_Combination":
                    attr.text = str(1) if IRA_Command_Combination else str(0)
                if attr.tag == "Out_Of_Order_Execution":
                    attr.text = str(1) if Out_Of_Order_Execution else str(0)
                if attr.tag == "ReverseCombination":
                    attr.text = str(1) if ReverseCombination else str(0)
                if attr.tag == "NaiveCombination":
                    attr.text = str(1) if NaiveCombination else str(0)
                if attr.tag == "LowPageFirst":
                    attr.text = str(1) if LowPageFirst else str(0)
                if attr.tag == "SOML":
                    attr.text = str(useSOML)
                if attr.tag == "RLVRAIDLayout":
                    attr.text = str(1) if UseRAIN else str(0)
                if attr.tag == "Flash_Parameter_Set":
                    for flash_attr in attr:
                        if flash_attr.tag == "Plane_No_Per_Die":
                            flash_attr.text = str(4 * useSOML) if useSOML else str(4)
                        if flash_attr.tag == "Page_Capacity":
                            flash_attr.text = (
                                str(int(16384 / useSOML)) if useSOML else str(16384)
                            )

    if not os.path.exists(logs_dir + logs_dir_postfix):
        subprocess.call(["mkdir", logs_dir + logs_dir_postfix])

    trace_name = ""
    if trace_path.endswith(".csvascii"):
        trace_name = ".".join(trace_path.split("/")[-1].split(".")[:-1])
    else:
        trace_name = trace_path.split("/")[-1]
    workload_dir = (
        logs_dir
        + logs_dir_postfix
        + "/"
        + trace_name
        + ("_SOML" if useSOML else "_IMP")
        + ("_LITA" if IRA_Command_Combination and ReverseCombination else "_NoLITA")
        + ("_RAIN" if UseRAIN else "_NoRAIN")
    )

    workload_xml_path = workload_dir + "/workload.xml"
    ssd_xml_path = workload_dir + "/ssdconfig.xml"

    command = ["mkdir", workload_dir]
    subprocess.call(command)
    tree.write(workload_xml_path)
    ssd_tree.write(ssd_xml_path)

    command = ["/home/haltz/MQSim/MQSim", "-i", ssd_xml_path, "-w", workload_xml_path]
    command_output = subprocess.call(command, stdout=open(workload_dir + "/log", "w"))
    print(
        "Thread {}\t trace {}\t intensivness {}\t RAIN {}\t".format(
            threading.current_thread().name,
            trace_name,
            intensiveness_factor,
            "Yes" if UseRAIN else "No",
        )
    )

def run_batch_traces(eval_traces, traces_dir, logs_dir, filesize_limit, intensiveness_factor_individual):
    tracefiles = glob.glob(traces_dir + "/*")

    thread_list = []

    subprocess.call(["rm", "-rf", logs_dir])
    subprocess.call(["rm", "-rf", "/home/haltz/MQSim/evaluation/*.pdf"])
    if not os.path.isdir(logs_dir):
        subprocess.call(["mkdir", logs_dir])

    selected_traces = []
    for trace in tracefiles:
        if os.path.getsize(trace) > filesize_limit:
            continue
        for trace_name in eval_traces:
            if trace.split("/")[-1].startswith(trace_name):
                selected_traces.append(trace)
                break

    for trace in tracefiles:
        if not trace in selected_traces:
            continue

        options = [
            [False, False, False, False],
            [False, False, False, True],
            # [False, True, True, False],
            # [False, True, True, True],
        ]
        Out_Of_Order_Execution = True
        LowPageFirst = False
        Ideal = False
        UseRAIN = False

        for [
            NaiveCombination,
            IRA_Command_Combination,
            ReverseCombination,
            UseRAIN,
        ] in options:
            for factor in intensiveness_factor_list:
                intensiveness_factor = factor
                for trace_shortname in intensiveness_factor_individual.keys():
                    if trace.split("/")[-1].startswith(trace_shortname):
                        intensiveness_factor = intensiveness_factor_individual[trace_shortname]
                thread = threading.Thread(
                    target=run_trace,
                    args=(
                        trace,
                        NaiveCombination,
                        IRA_Command_Combination,
                        Out_Of_Order_Execution,
                        LowPageFirst,
                        ReverseCombination,
                        UseRAIN,
                        intensiveness_factor,
                        logs_dir,
                        str(factor),
                    ),
                )
                thread_list.append(thread)
                thread.start()

    for thread in thread_list:
        thread.join()

if __name__ == "__main__":
    eval_traces = []
    logs_dir = "./evaluation/Logs/"
    traces_dir = "/data/haltz/trace-tools/output_traces/output_msrc_traces"
    batch_msrc = ["hm_0", "hm_1", "mds_1", "prn_1", "proj_3", "proj_4", "rsrch_2", "src1_0", "src1_1", "src2_1", "stg_1", "usr_0", "usr_2", "wdev_0", "web_2"]
    intensiveness_factor_list = [30]
    intensiveness_factor_individual = {
        # "proj_3" : 30,
        # "proj_4" : 35,
        # "mds_1" : 50,
        # "prn_1" : 60
        "no" : "no"
    }
    eval_traces = batch_msrc

    # trace_dir = todo
    # batch_msr_enterprise = ["exch_1", "exch_2", "BuildServer", "DADS", "DAP", "DTR", "Financial1", "Financial2", "LiveMapsBackEnd", "MSNStorageCFS", "MSNStorageFileServer", "RadiusAuthentication", "RadiusBackEndSQLServer"]

    # traces_dir = "/data/haltz/trace-tools/output_traces/output_systor_traces"
    # batch_ali = ["aliblock_143", "aliblock_215", "aliblock_220", "aliblock_252", "aliblock_271", "aliblock_284"]
    # eval_traces = batch_ali

    # For systor, deep QD (such as 4096) can bring more performance benefit.
    # traces_dir = "/data/haltz/trace-tools/output_traces/output_systor_traces"
    # allfiles = os.listdir(traces_dir)
    # intensiveness_factor_list = [25]
    # intensiveness_factor_individual : Dict[str, int] = {}
    # batch_systor = []
    # for file in allfiles:
    #     if file.startswith("20160216"):
    #         batch_systor.append(file)
    # eval_traces = batch_systor

    # traces_dir = "/data/haltz/inspurssd/traces/rocksdb-trace"
    # batch_rocks = ["ssdtrace-01", "ssdtrace-10"]
    # intensiveness_factor_list = [1]
    # intensiveness_factor_individual : Dict[str, int] = {}
    # eval_traces = batch_rocks

    if not logs_dir.endswith("/"):
        logs_dir = logs_dir + "/"
    filesize_limit = 1000 * 1024 * 1024
    run_batch_traces(eval_traces, traces_dir, logs_dir, filesize_limit, intensiveness_factor_individual)

    plt.figure(figsize=(4, 2))
    trace_cdf(logs_dir)
