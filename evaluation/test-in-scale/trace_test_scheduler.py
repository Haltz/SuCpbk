import xml.etree.ElementTree as ET
import glob
import threading
import subprocess
import os
from matplotlib.container import BarContainer
import matplotlib.pyplot as plt
import matplotlib.font_manager as fm
import numpy as np
from matplotlib.ticker import FuncFormatter

# If font is not found: rm ~/.cache/matplotlib -rf
plt.rcParams["font.sans-serif"] = "Calisto MT"
plt.rc("axes", unicode_minus=False)
traces_dir = "/data/haltz/MQSimTrace"
# traces_dir = '/home/haltz/ssdsim/traces'
useSOML = 0  # number of SOML subpage for a full page.
# scale_test_logs_dir = '/home/haltz/LotharLogs/' + \
#     ('IMP-2023.6.13-1' if not useSOML else 'SOML-2023.6.13-1')
scale_test_logs_dir = "./evaluation/Logs"
# scale_test_logs_dir = '/home/haltz/2023DATE-LITA-SOML-Intensive25T-Logs'
cdf_start_probability = 0.99
eval_traces: list = []
CompareAvgRead = True

labels = [
    "_NoNaiveCombination_NoIRA_NoQuickTransfer",
    "_NoNaiveCombination_IRA_NoQuickTransfer",
    "_NoNaiveCombination_NoIRA_QuickTransfer",
    "_NoNaiveCombination_IRA_QuickTransfer",
]

labelsStr = [
    "BL",
    "BL-L",
    "BL-T",
    "BL-LT",
]

# IMP Intensiveness Sensitivity
VALS = [
    [1, 0.983, 0.948],
    [1, 0.9, 0.872],
    [1, 0.612, 0.6],
    [1, 0.373, 0.367],
    [1, 0.295, 0.292],
]

VALS_TAG = ["0.434ms", "0.671ms", "2.404ms", "6.642ms", "17.013ms"]

# SOML Intensiveness Sensitivity
VALS = [
    [1, 0.997, 0.954],
    [1, 0.929, 0.9],
    [1, 0.926, 0.906],
    [1, 0.839, 0.838],
    [1, 0.72, 0.718],
]

VALS_TAG = ["0.46ms", "1.19ms", "2.99ms", "9.99ms", "26.943ms"]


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


def trace_result():
    avg_read_time = {}
    comparison = {}
    transaction_exec_time = {}
    cmp_transaction_exec_time = {}
    request_wait_time = {}
    cmp_request_wait_time = {}
    cmd_parallelism = {}
    cmd_parallelism_res = {}
    idletime = {}
    idletime_res = {}
    # search for all subdirectories
    for subdir in os.listdir(scale_test_logs_dir):
        subdir_path = os.path.join(scale_test_logs_dir, subdir)
        if os.path.isdir(subdir_path):
            # check if the workload_scenario_3.xml file exists
            xml_file = os.path.join(subdir_path, "workload_scenario_1.xml")
            if os.path.exists(xml_file):
                # parse the XML file
                tree = ET.parse(xml_file)
                root = tree.getroot()

                # extract desired values
                # read_time = root.find("SSDDevice").find("SSDDevice.HostInterface").find(
                #     "SSDDevice.IO_Stream").find("Average_Read_Transaction_Turnaround_Time").text
                # End_To_End_Read_Delay
                read_time = (
                    root.find("Host")
                    .find("Host.IO_Flow")
                    .find(
                        "Device_Read_Response_Time"
                        if CompareAvgRead
                        else "Device_Write_Response_Time"
                    )
                    .text
                )

                exec_time = (
                    root.find("SSDDevice")
                    .find("SSDDevice.HostInterface")
                    .find("SSDDevice.IO_Stream")
                    .find("Average_Read_Transaction_Execution_Time")
                    .text
                )
                # wait_time = root.find("Host").find("Host.IO_Flow").find(
                #     "AverageMaxTransactionWaitTime").text
                wait_time = (
                    root.find("SSDDevice")
                    .find("SSDDevice.HostInterface")
                    .find("SSDDevice.IO_Stream")
                    .find("Average_Read_Transaction_Waiting_Time")
                    .text
                )

                # labels: _IRA and _NoIRA
                for label in labels:
                    if subdir.endswith(label):
                        tracename = subdir[: -len(label)]
                        if tracename not in avg_read_time:
                            avg_read_time[tracename] = {}
                            transaction_exec_time[tracename] = {}
                            request_wait_time[tracename] = {}
                        avg_read_time[tracename][label] = read_time
                        transaction_exec_time[tracename][label] = float(exec_time)
                        request_wait_time[tracename][label] = float(wait_time)

                        log_file = os.path.join(subdir_path, "log")
                        if os.path.exists(log_file):
                            with open(log_file, "r") as reader:
                                cmdParallelismRes = ""
                                idletimeRes = ""
                                for line in reader.readlines():
                                    if line.startswith("CommandParallelismNr"):
                                        cmdParallelismRes = line.strip()
                                    if line.startswith("Waste Time:"):
                                        idletimeRes = line.strip()
                                if tracename not in cmd_parallelism:
                                    cmd_parallelism[tracename] = {}
                                    idletime[tracename] = {}
                                commandsNr, commandsSum = 0, 0
                                for idx, v in enumerate(
                                    [int(x) for x in cmdParallelismRes.split(" ")[1:]],
                                    1,
                                ):
                                    commandsSum += idx * v
                                    commandsNr += v
                                    print(tracename, idx, v)
                                cmd_parallelism[tracename][label] = (
                                    commandsSum / commandsNr
                                )
                                idletime[tracename][label] = int(
                                    idletimeRes.split(" ")[-1]
                                )

    for trace in avg_read_time:
        for label in labels:
            if label not in avg_read_time[trace]:
                continue
            if float(avg_read_time[trace][label]) == 0.0:
                continue

            if trace not in comparison:
                comparison[trace] = []
                cmp_transaction_exec_time[trace] = []
                cmp_request_wait_time[trace] = []

            comparison[trace].append(float(avg_read_time[trace][label]))
            cmp_transaction_exec_time[trace].append(
                float(transaction_exec_time[trace][label])
            )
            cmp_request_wait_time[trace].append(float(request_wait_time[trace][label]))

            if trace not in cmd_parallelism_res:
                cmd_parallelism_res[trace] = []
                idletime_res[trace] = []

            cmd_parallelism_res[trace].append(float(cmd_parallelism[trace][label]))
            idletime_res[trace].append(float(idletime[trace][label]))

    return (
        comparison,
        cmp_transaction_exec_time,
        cmp_request_wait_time,
        cmd_parallelism_res,
        idletime_res,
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
            if item >= cdf_start_probability:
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
    plt.legend(loc="upper center", bbox_to_anchor=(0.5, 1.25), ncol=4)
    plt.savefig(figsavepath, format="pdf", bbox_inches="tight")
    plt.clf()


def trace_cdf():
    traces_read_time_cdf_str = {}
    # search for all subdirectories
    for subdir in os.listdir(scale_test_logs_dir):
        subdir_path = os.path.join(scale_test_logs_dir, subdir)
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
    QuickTransfer,
):
    tree = ET.parse("./evaluation/dev/workload.xml")
    ssd_tree = ET.parse("./evaluation/dev/ssdconfig.xml")
    root = tree.getroot()
    ssd_root = ssd_tree.getroot()

    for scenario in root:
        if scenario.tag == "IO_Scenario":
            for flow in scenario:
                if flow.tag == "IO_Flow_Parameter_Set_Trace_Based":
                    for attr in flow:
                        if attr.tag == "File_Path":
                            attr.text = trace_path
                        if attr.tag == "Plane_IDs":
                            attr.text = ",".join(
                                [
                                    str(i)
                                    for i in (
                                        range(4 * useSOML) if useSOML else range(4)
                                    )
                                ]
                            )
                if flow.tag == "IO_Flow_Parameter_Set_Synthetic":
                    for attr in flow:
                        if attr.tag == "Plane_IDs":
                            attr.text = ",".join(
                                [
                                    str(i)
                                    for i in (
                                        range(4 * useSOML) if useSOML else range(4)
                                    )
                                ]
                            )

    for device_param in ssd_root:
        if device_param.tag == "Device_Parameter_Set":
            for attr in device_param:
                if attr.tag == "IRA_Command_Combination":
                    attr.text = str(1) if IRA_Command_Combination else str(0)
                if attr.tag == "Out_Of_Order_Execution":
                    attr.text = str(1) if Out_Of_Order_Execution else str(0)
                if attr.tag == "QuickTransfer":
                    attr.text = str(1) if QuickTransfer else str(0)
                if attr.tag == "NaiveCombination":
                    attr.text = str(1) if NaiveCombination else str(0)
                if attr.tag == "LowPageFirst":
                    attr.text = str(1) if LowPageFirst else str(0)
                if attr.tag == "SOML":
                    attr.text = str(useSOML)
                if attr.tag == "Flash_Parameter_Set":
                    for flash_attr in attr:
                        if flash_attr.tag == "Plane_No_Per_Die":
                            flash_attr.text = str(4 * useSOML) if useSOML else str(4)
                        if flash_attr.tag == "Page_Capacity":
                            flash_attr.text = (
                                str(int(16384 / useSOML)) if useSOML else str(16384)
                            )

    trace_name = ".".join(trace_path.split("/")[-1].split(".")[:-1])
    workload_dir = (
        scale_test_logs_dir
        + "/"
        + trace_name
        + ("_SOML" if useSOML else "_IMP")
        + ("_NaiveCombination" if NaiveCombination else "_NoNaiveCombination")
        + ("_IRA" if IRA_Command_Combination else "_NoIRA")
        + ("_QuickTransfer" if QuickTransfer else "_NoQuickTransfer")
    )

    workload_xml_path = workload_dir + "/workload.xml"
    ssd_xml_path = workload_dir + "/ssdconfig.xml"

    command = ["mkdir", workload_dir]
    subprocess.call(command)
    tree.write(workload_xml_path)
    ssd_tree.write(ssd_xml_path)

    command = ["./MQSim", "-i", ssd_xml_path, "-w", workload_xml_path]
    command_output = subprocess.call(command, stdout=open(workload_dir + "/log", "w"))
    print(
        "Thread {} executed with tracename - {}, dir: {}".format(
            threading.current_thread().name, trace_name, workload_dir
        )
    )


def run_synthetic_workload(
    distribution: str,
    NaiveCombination,
    IRA_Command_Combination,
    Out_Of_Order_Execution,
    LowPageFirst,
    QuickTransfer,
):
    tree = ET.parse("./evaluation/dev/workload_for_synthetic.xml")
    ssd_tree = ET.parse("./evaluation/dev/ssdconfig.xml")
    root = tree.getroot()
    ssd_root = ssd_tree.getroot()

    for scenario in root:
        if scenario.tag == "IO_Scenario":
            for flow in scenario:
                if flow.tag == "IO_Flow_Parameter_Set_Synthetic":
                    apply_distribution = False
                    for attr in flow:
                        if attr.tag == "Read_Percentage":
                            if attr.text is str and int(attr.text) == 100:
                                apply_distribution = True
                        if attr.tag == "Plane_IDs":
                            attr.text = ",".join(
                                [
                                    str(i)
                                    for i in (
                                        range(4 * useSOML) if useSOML else range(4)
                                    )
                                ]
                            )
                    if apply_distribution:
                        for attr in flow:
                            if attr.tag == "Address_Distribution":
                                attr.text = distribution

    for device_param in ssd_root:
        if device_param.tag == "Device_Parameter_Set":
            for attr in device_param:
                if attr.tag == "IRA_Command_Combination":
                    attr.text = str(1) if IRA_Command_Combination else str(0)
                if attr.tag == "Out_Of_Order_Execution":
                    attr.text = str(1) if Out_Of_Order_Execution else str(0)
                if attr.tag == "QuickTransfer":
                    attr.text = str(1) if QuickTransfer else str(0)
                if attr.tag == "NaiveCombination":
                    attr.text = str(1) if NaiveCombination else str(0)
                if attr.tag == "LowPageFirst":
                    attr.text = str(1) if LowPageFirst else str(0)
                if attr.tag == "SOML":
                    attr.text = str(useSOML)
                if attr.tag == "Flash_Parameter_Set":
                    for flash_attr in attr:
                        if flash_attr.tag == "Plane_No_Per_Die":
                            flash_attr.text = str(4 * useSOML) if useSOML else str(4)
                        if flash_attr.tag == "Page_Capacity":
                            flash_attr.text = (
                                str(int(16384 / useSOML)) if useSOML else str(16384)
                            )

    trace_name = distribution.lower()
    workload_dir = (
        scale_test_logs_dir
        + "/"
        + trace_name
        + ("_SOML" if useSOML else "_IMP")
        + ("_NaiveCombination" if NaiveCombination else "_NoNaiveCombination")
        + ("_IRA" if IRA_Command_Combination else "_NoIRA")
        + ("_QuickTransfer" if QuickTransfer else "_NoQuickTransfer")
    )

    workload_xml_path = workload_dir + "/workload.xml"
    ssd_xml_path = workload_dir + "/ssdconfig.xml"

    command = ["mkdir", workload_dir]
    subprocess.call(command)
    tree.write(workload_xml_path)
    ssd_tree.write(ssd_xml_path)

    command = ["./MQSim", "-i", ssd_xml_path, "-w", workload_xml_path]
    command_output = subprocess.call(command, stdout=open(workload_dir + "/log", "w"))
    print(
        "Thread {} executed with tracename - {}, dir: {}".format(
            threading.current_thread().name, trace_name, workload_dir
        )
    )


def run_batch_traces():
    tracefiles = glob.glob(traces_dir + "/*")

    thread_list = []

    subprocess.call(["rm", "-rf", scale_test_logs_dir])
    subprocess.call(["rm", "-rf", "./evaluation/*.pdf"])
    if not os.path.isdir(scale_test_logs_dir):
        subprocess.call(["mkdir", scale_test_logs_dir])

    for trace in tracefiles:
        if trace.split("/")[-1].split(".")[0] not in [
            traceStrStrip(trace) for trace in eval_traces
        ]:
            continue

        options = [
            [False, False, False],
            [False, True, False],
            [False, False, True],
            [False, True, True],
        ]
        Out_Of_Order_Execution = True
        LowPageFirst = False
        Ideal = False

        for [NaiveCombination, IRA_Command_Combination, QuickTransfer] in options:
            thread = threading.Thread(
                target=run_trace,
                args=(
                    trace,
                    NaiveCombination,
                    IRA_Command_Combination,
                    Out_Of_Order_Execution,
                    LowPageFirst,
                    QuickTransfer,
                ),
            )
            thread_list.append(thread)
            thread.start()

    for thread in thread_list:
        thread.join()


class BarPlotter:
    def __init__(self) -> None:
        self.BarWidth = 0.2

    def BarPlot(
        self,
        labellist: list,
        traceList: list,
        valueDict: dict,
        figureSize=(3, 3),
        figpath="./MatPlotFig.pdf",
        normlize=True,
    ) -> None:
        x_values = np.arange(len(traceList) + 1)
        plt.figure(figsize=figureSize)
        ylimLowerBound, ylimUpperBound = 1, 0
        baseline_val: list = []
        baseline_bars: BarContainer
        for idx, label in enumerate(labellist):
            y = [
                (
                    valueDict[trace][idx] / valueDict[trace][0]
                    if normlize
                    else valueDict[trace][idx]
                )
                for trace in traceList
            ]
            original_y = [
                (valueDict[trace][idx] if normlize else valueDict[trace][idx])
                for trace in traceList
            ]
            y.append(geometric_mean(y))
            original_y.append(geometric_mean(original_y))
            print(label, [int(1000 * v) / 1000 for v in y])
            ylimLowerBound = min(ylimLowerBound, min(y))
            ylimUpperBound = max(ylimUpperBound, max(y))
            bars = plt.bar(
                x_values - self.BarWidth * 1 + self.BarWidth * idx,
                y,
                width=self.BarWidth,
                align="center",
                label=str(labellist[idx]),
            )
            if idx == 0:
                if original_y[0] > 1000:
                    baseline_val = [str(int(el / 10) / 100) + "ms" for el in original_y]
                else:
                    baseline_val = [str(el) + "us" for el in original_y]
                if original_y[-1] > 1000 * 1000:
                    original_y = [int(val / (1000 * 1000)) for val in original_y]
                    baseline_val = [str(int(el / 10) / 100) + "s" for el in original_y]
                baseline_bars = bars
        xticks = [traceStrStrip(_) for _ in traceList]
        xticks.append("geomean")
        print(baseline_val)

        plt.xticks(x_values, labels=xticks, rotation=90)
        for idx, p in enumerate(baseline_bars):
            height = p.get_height()
            plt.annotate(
                "{}".format(baseline_val[idx]),
                xy=(p.get_x() + p.get_width() / 2, height * 0.97),
                xytext=(0, 3),  # 3 points vertical offset
                textcoords="offset points",
                ha="center",
                va="bottom",
                rotation=30,
                fontsize=5,
            )

        plt.legend(fontsize="6", loc="upper center", bbox_to_anchor=(0.5, 1.2), ncol=3)
        plt.ylim(
            max(int(10 * (ylimLowerBound - 0.1)) / 10, 0),
            int(10 * (ylimUpperBound + 0.1)) / 10,
        )
        plt.savefig(figpath, format="pdf", bbox_inches="tight")
        plt.clf()

        return None

    def QueueDepthPlot(
        self, labellist: list, figureSize=(2.5, 1.5), figpath="./MatPlotFig.pdf"
    ) -> None:
        QD = VALS
        # QDA = []
        # for idx, _ in enumerate(QD[0]):
        #     QDA.append([x[idx] for x in QD])
        # print(QDA)
        xlist = [10, 20, 30, 40, 50]
        x_values = np.arange(len(QD))
        plt.figure(figsize=figureSize)
        ylimLowerBound, ylimUpperBound = 1, 0
        baseline_bars: BarContainer
        for idx, label in enumerate(labellist):
            y = [x[idx] for x in QD]
            print(label, [int(1000 * v) / 1000 for v in y])
            ylimLowerBound = int(min(ylimLowerBound, min(y)))
            ylimUpperBound = int(max(ylimUpperBound, max(y)))
            bars = plt.bar(
                x_values - self.BarWidth * 1 + self.BarWidth * idx,
                y,
                width=self.BarWidth,
                align="center",
                label=str(labellist[idx]),
            )
            if idx == 0:
                baseline_bars = bars

        xticks = xlist
        for idx, p in enumerate(baseline_bars):
            height = p.get_height()
            plt.annotate(
                "{}".format(VALS_TAG[idx]),
                xy=(p.get_x() + p.get_width() / 2, height * 0.98),
                xytext=(0, 3),  # 3 points vertical offset
                textcoords="offset points",
                ha="center",
                va="bottom",
                rotation=0,
                fontsize=5,
            )

        plt.xticks(x_values, labels=xticks, rotation=90)
        plt.legend(fontsize="6", loc="upper center", bbox_to_anchor=(0.5, 1.25), ncol=3)
        plt.ylim(
            max(int(10 * (ylimLowerBound - 0.1)) / 10, 0),
            int(10 * (ylimUpperBound + 0.1)) / 10,
        )
        plt.savefig(figpath, format="pdf", bbox_inches="tight")
        plt.clf()

        return None


if __name__ == "__main__":
    eval_traces = [
        # "BuildServer",
        # "DADS",
        # "DAP",
        # "DTR",
        # "exch_1",
        # "exch_2",
        # "Financial1",
        # "Financial2",
        # "hm_0",
        # "hm_1",
        # "LiveMapsBackEnd",
        # "madmax_1",
        "mds_0",
        "mds_1",
        # "MSNStorageCFS",
        # "MSNStorageFileServer",
        "prn_0",
        "prn_1",
        # "proj_0",
        # "proj_1",
        # "proj_2",
        "proj_3",
        "proj_4",
        # "prxy_0",
        # "prxy_1",
        # "RadiusAuthentication",
        # "RadiusBackEndSQLServer",
        # "rsrch_0",
        # "rsrch_1",
        # "rsrch_2",
        # "src1_0",
        # "src1_1",
        # "src1_2",
        # "src2_0",
        # "src2_1",
        # "src2_2",
        # "ssdtrace-01",
        # "ssdtrace-02",
        # "stg_0",
        # "stg_1",
        # "tpcc_1",
        # "tpce",
        # "ts_0",
        # "usr_0",
        # "usr_1",
        # "usr_2",
        # "wdev_0",
        # "wdev_1",
        # "wdev_2",
        # "wdev_3",
        # "web_0",
        # "web_1",
        # "web_2",
        # "web_3",
        # "webmail_1",
        # "webmail_2",
        # "webonline_1",
        # "webonline_2",
        # "WebSearch1",
        # "WebSearch2",
        # "WebSearch3",
    ]

    run_batch_traces()

    popTraces: list = []

    (
        AvgLatency,
        TransactionExecTime,
        TransactionWaitTime,
        CmdParallelism,
        IdleTime,
    ) = trace_result()

    TraceOrder = eval_traces
    TraceOrder = [trace + ("_SOML" if useSOML else "_IMP") for trace in TraceOrder]

    pltInstance = BarPlotter()
    fig_size = (5, 1.5)
    print("*** Read Response Time ***")
    pltInstance.BarPlot(
        labelsStr,
        TraceOrder,
        AvgLatency,
        fig_size,
        "./evaluation/Logs_AvgReadRespTime.pdf",
    )
    print("*** Idle Time ***")
    pltInstance.BarPlot(
        labelsStr,
        TraceOrder,
        IdleTime,
        fig_size,
        "./evaluation/Logs_AvgIdleTime.pdf",
    )
    print("*** Transaction Execution Time ***")
    pltInstance.BarPlot(
        labelsStr,
        TraceOrder,
        TransactionExecTime,
        fig_size,
        "./evaluation/Logs_TransactionExecTime.pdf",
        normlize=False,
    )
    print("*** Transaction Wait Time ***")
    pltInstance.BarPlot(
        labelsStr,
        TraceOrder,
        TransactionWaitTime,
        fig_size,
        "./evaluation/Logs_TransactionWaitTime.pdf",
    )
    print("*** Command Parallelism ***")
    pltInstance.BarPlot(
        labelsStr,
        TraceOrder,
        CmdParallelism,
        fig_size,
        "./evaluation/Logs_CmdParallelism.pdf",
        normlize=False,
    )
    print("*** Intensiveness Scalability ***")
    pltInstance.QueueDepthPlot(
        labellist=labelsStr, figpath="./evaluation/Logs_QD_Scale.pdf"
    )

    plt.figure(figsize=(4, 2))
    trace_cdf()
