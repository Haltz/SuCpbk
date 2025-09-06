import xml.etree.ElementTree as ET
import glob
import threading
import subprocess
import os
import matplotlib.pyplot as plt
import matplotlib as mpl
import numpy as np

traces_dir = '/home/haltz/ssdsim/traces'
scale_test_logs_dir = '/home/haltz/MQSim/evaluation/Logs'
workspace_dir = '/home/haltz/MQSim'
cdf_start_probability = 0.95
plt.rcParams['font.sans-serif'] = 'Calisto MT'
plt.rc('axes', unicode_minus=False)

# Please run with `+ 'TLC'` with TLC Configuration first
# and then run without `+ 'TLC'` with QLC Configuration
# then you get all needed results.

labels = [
    "_2Chips_4PlanesTLC",
    "_4Chips_2PlanesTLC",
    "_8Chips_1PlanesTLC",
    "_2Chips_4Planes",
    "_4Chips_2Planes",
    "_8Chips_1Planes",
]

labelsStr = ["2CH/4PL TLC", "4CH/2PL TLC", "8CH/1PL TLC", "2CH/4PL QLC", "4CH/2PL QLC", "8CH/1PL QLC"]
TraceOrder = ['mds_0', 'mds_1', 'hm_1', 'usr_0',
                   'src2_1', 'stg_0', 'ts_0', 'proj_1', 'proj_4']


def geometric_mean(nums):
    """Calculate the geometric mean of a list of numbers."""
    product = 1
    for num in nums:
        product *= num
    return pow(product, 1/len(nums))


def run_trace(trace_path, nChips, nPlanes):
    tree = ET.parse('/home/haltz/MQSim/evaluation/dev/workload.xml')
    ssd_tree = ET.parse('/home/haltz/MQSim/evaluation/dev/ssdconfig.xml')
    root = tree.getroot()
    ssd_root = ssd_tree.getroot()

    for scenario in root:
        if scenario.tag == 'IO_Scenario':
            for flow in scenario:
                if flow.tag == 'IO_Flow_Parameter_Set_Trace_Based':
                    for attr in flow:
                        if attr.tag == 'File_Path':
                            attr.text = trace_path
                for attr in flow:
                    if attr.tag == 'Chip_IDs':
                        attr.text = ','.join([str(i) for i in range(nChips)])
                    if attr.tag == 'Plane_IDs':
                        attr.text = ','.join([str(i) for i in range(nPlanes)])
    for device_param in ssd_root:
        if device_param.tag == 'Device_Parameter_Set':
            for par in device_param:
                if par.tag == 'Flash_Parameter_Set':
                    for attr in par:
                        if attr.tag == 'Plane_No_Per_Die':
                            attr.text = str(nPlanes)
                if par.tag == 'Chip_No_Per_Channel':
                    par.text = str(nChips)

    trace_name = trace_path.split('/')[-1].split('.')[0]
    workload_dir = scale_test_logs_dir + "/" + trace_name + \
        ('_' + str(nChips) + 'Chips') + \
        ('_' + str(nPlanes) + 'Planes') + 'TLC'
    workload_xml_path = workload_dir + "/workload.xml"
    ssd_xml_path = workload_dir + "/ssdconfig.xml"

    command = ['mkdir', workload_dir]
    subprocess.call(command)
    tree.write(workload_xml_path)
    ssd_tree.write(ssd_xml_path)

    command = ['/home/haltz/MQSim/MQSim', '-i',
               ssd_xml_path, '-w', workload_xml_path]
    command_output = subprocess.call(
        command, stdout=open(workload_dir + '/log', 'w'))
    print('Thread {} executed with tracename - {}, dir: {}'.format(
        threading.current_thread().name, trace_name, workload_dir))


def run():
    tracefiles = glob.glob('/data/haltz/MQSimTrace' + '/*.csvascii')

    thread_list = []

    # subprocess.call(['rm', '-rf', scale_test_logs_dir])
    subprocess.call(['mkdir', scale_test_logs_dir])

    allow_traces = ['mds_0', 'mds_1', 'hm_1', 'usr_0',
                   'src2_1', 'stg_0', 'ts_0', 'proj_1', 'proj_4']

    for trace in tracefiles:
        if len(allow_traces) > 0 and trace.split('/')[-1].split('.')[0] not in allow_traces:
            continue

        options = [
            [8, 1],
            [4, 2],
            [2, 4],
        ]

        for [nChips, nPlanes] in options:
            thread = threading.Thread(
                target=run_trace, args=(trace, nChips, nPlanes))
            thread_list.append(thread)
            thread.start()

    for thread in thread_list:
        thread.join()


def trace_result():
    read_turnaround_time_dict = {}
    total_time, idle_time = {}, {}
    # search for all subdirectories
    for subdir in os.listdir(scale_test_logs_dir):
        subdir_path = os.path.join(scale_test_logs_dir, subdir)
        if os.path.isdir(subdir_path):
            # check if the workload_scenario_2.xml file exists
            xml_file = os.path.join(subdir_path, 'workload_scenario_1.xml')
            log = os.path.join(subdir_path, 'log')

            if os.path.exists(xml_file):
                # parse the XML file
                tree = ET.parse(xml_file)
                root = tree.getroot()

                # extract desired values
                # read_turnaround_time = root.find("SSDDevice").find("SSDDevice.HostInterface").find(
                #     "SSDDevice.IO_Stream").find("Average_Read_Transaction_Turnaround_Time").text
                # read_turnaround_time = root.find("SSDDevice").find("SSDDevice.HostInterface").find(
                #     "SSDDevice.IO_Stream").find("Average_Read_Transaction_Execution_Time").text
                read_turnaround_time = root.find("Host").find("Host.IO_Flow").find("End_To_End_Read_Delay").text
                # read_turnaround_time = root.find("Host").find("Host.IO_Flow").find("Device_Read_Response_Time").text

                # labels: _IRA and _NoIRA
                for label in labels:
                    if subdir.endswith(label):
                        tracename = subdir[:-len(label)]
                        if int(read_turnaround_time) == 0:
                            break
                        if tracename not in read_turnaround_time_dict.keys():
                            read_turnaround_time_dict[tracename] = {}
                        read_turnaround_time_dict[tracename][label] = int(
                            read_turnaround_time)

            if os.path.exists(log):
                with open(log, 'r') as reader:
                    for label in labels:
                        if subdir.endswith(label):
                            tracename = subdir[:-len(label)]
                            for line in reader.readlines():
                                if line.startswith('Total Time:'):
                                    if tracename not in total_time.keys():
                                        total_time[tracename] = {}
                                    total_time[tracename][label] = int(
                                        line.split(' ')[-1].strip())
                                if line.startswith('Waste Time:'):
                                    if tracename not in idle_time.keys():
                                        idle_time[tracename] = {}
                                    idle_time[tracename][label] = int(
                                        line.split(' ')[-1].strip())

    return read_turnaround_time_dict, idle_time, total_time


def plot_idle_time():
    _, idle_time, total_time = trace_result()

    x_values = np.arange(len(TraceOrder) + 1)
    bar_width = 0.15
    plt.figure(figsize=(6, 1))

    # plot each bar pair for each data item
    # for idx,trace in enumerate(norm_lat.keys()):
    idxCnt = 0
    for idx, label in enumerate(labels):
        if label == '_8Chips_1Planes' or label == '_8Chips_1PlanesTLC':
            continue
        y = [idle_time[trace][label] / total_time[trace][label]
             for trace in TraceOrder]
        y.append(geometric_mean(y))
        plt.bar(x_values-bar_width*1.5+bar_width*idxCnt, y,
               width=bar_width, align='center', label=labelsStr[idx])
        idxCnt = idxCnt + 1
        print("idletime ", y)

    # add x-axis tick labels
    xlabels = list(TraceOrder)
    xlabels.append("geomean")

    plt.xticks(x_values, labels=xlabels, rotation=45)

    # add labels and title
    # plt.ylabel('Percentage of Idle Time over Total Time')
    plt.legend(fontsize="6", loc="upper center", bbox_to_anchor=(0.5, 1.25), ncol=2)
    # ax.set_ylim([0.8, 1])

    # display the plot
    plt.savefig(scale_test_logs_dir + "_" + "MotivationArchIdleTime.pdf",
                format='pdf', bbox_inches='tight')

    plt.clf()


def plot_average_read_latency():
    average_read_latency, _, _ = trace_result()

    x_values = np.arange(len(TraceOrder) + 1)
    bar_width = 0.15
    plt.figure(figsize=(6, 1))

    # plot each bar pair for each data item
    # for idx,trace in enumerate(norm_lat.keys()):
    for idx, label in enumerate(labels):
        y = [average_read_latency[trace][label] / average_read_latency[trace]
             [labels[0]] for trace in TraceOrder]
        y.append(geometric_mean(y))
        print("read latency ", y)
        plt.bar(x_values-bar_width*2+bar_width*idx, y,
               width=bar_width, align='center', label=labelsStr[idx])

    # add x-axis tick labels
    xlabels = list(TraceOrder)
    xlabels.append("geomean")
    plt.xticks(x_values, labels=xlabels, rotation=45)

    # add labels and title
    # plt.ylabel('Normalized Average Read Latency')
    # plt.ylim([0.5, 1.05])

    # display the plot
    plt.legend(fontsize="6", loc="upper center", bbox_to_anchor=(0.5, 1.25), ncol=3)
    plt.savefig(scale_test_logs_dir + "_" + "MotivationArchAvgReadLatency.pdf",
                format='pdf', bbox_inches='tight')

    plt.clf()


if __name__ == '__main__':
    # run()
    plot_idle_time()
    plot_average_read_latency()
