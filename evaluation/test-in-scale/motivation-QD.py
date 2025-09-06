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

labels = [
    "_16QD",
    "_32QD",
    "_64QD",
    "_128QD",
]


def run_trace(trace_path, io_queue_depth):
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
    for device_param in ssd_root:
        if device_param.tag == 'Device_Parameter_Set':
            for attr in device_param:
                if attr.tag == 'IO_Queue_Depth':
                    attr.text = str(io_queue_depth)
                if attr.tag == 'Queue_Fetch_Size':
                    attr.text = str(io_queue_depth)

    trace_name = trace_path.split('/')[-1].split('.')[0]
    workload_dir = scale_test_logs_dir + "/" + trace_name + \
        ('_' + str(io_queue_depth) + 'QD')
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
    tracefiles = glob.glob('/home/haltz/ssdsim/traces' + '/*.csvascii')

    thread_list = []

    subprocess.call(['rm', '-rf', scale_test_logs_dir])
    subprocess.call(['mkdir', scale_test_logs_dir])

    ignore_traces = ['src1_0', 'src1_1', 'usr_2',
                     'proj_1', 'proj_2', 'usr_1', 'prxy_0', 'prxy_1']
    allow_traces = []

    for trace in tracefiles:
        if trace.split('/')[-1].split('.')[0] in ignore_traces:
            print("Ignore trace: " + trace.split('/')[-1].split('.')[0])
            continue

        if len(allow_traces) > 0 and trace.split('/')[-1].split('.')[0] not in allow_traces:
            continue

        options = [
            [16], [32], [64], [128]
        ]

        for [io_queue_depth] in options:
            thread = threading.Thread(
                target=run_trace, args=(trace, io_queue_depth))
            thread_list.append(thread)
            thread.start()

    for thread in thread_list:
        thread.join()


def trace_result():
    read_wait_time_dict = {}
    # search for all subdirectories
    for subdir in os.listdir(scale_test_logs_dir):
        subdir_path = os.path.join(scale_test_logs_dir, subdir)
        if os.path.isdir(subdir_path):
            # check if the workload_scenario_2.xml file exists
            xml_file = os.path.join(subdir_path, 'workload_scenario_2.xml')
            log = os.path.join(subdir_path, 'log')

            if os.path.exists(xml_file):
                # parse the XML file
                tree = ET.parse(xml_file)
                root = tree.getroot()

                # extract desired values
                read_waiting_time = root.find("SSDDevice").find("SSDDevice.HostInterface").find(
                    "SSDDevice.IO_Stream").find("Average_Read_Transaction_Waiting_Time").text
                read_total_time = root.find("SSDDevice").find("SSDDevice.HostInterface").find(
                    "SSDDevice.IO_Stream").find("Average_Read_Transaction_Turnaround_Time").text

                # labels: _IRA and _NoIRA
                for label in labels:
                    if subdir.endswith(label):
                        tracename = subdir[:-len(label)]
                        if int(read_waiting_time) == 0:
                            break
                        if tracename not in read_wait_time_dict.keys():
                            read_wait_time_dict[tracename] = {}
                        read_wait_time_dict[tracename][label] = int(
                            read_waiting_time) / int(read_total_time)

    return read_wait_time_dict


def plot_queue_waiting_time():
    read_waiting_time_dict = trace_result()

    x_values = np.arange(len(read_waiting_time_dict.keys()))
    bar_width = 0.2

    fig, ax = plt.subplots()

    # plot each bar pair for each data item
    # for idx,trace in enumerate(norm_lat.keys()):
    for idx, label in enumerate(labels):
        if label == '_4Chips_1Planes':
            continue
        ax.bar(x_values-bar_width*0.5+bar_width*idx, [read_waiting_time_dict[trace][label] for trace in read_waiting_time_dict.keys()],
               width=bar_width, align='center', label=" "+str(label))

    # add x-axis tick labels
    plt.xticks(x_values, labels=read_waiting_time_dict.keys(), rotation=90)

    # add labels and title
    plt.ylabel('Percentage of Queue Waiting Time')
    # ax.set_ylim([0.8, 1])

    # display the plot
    plt.legend()
    plt.savefig(scale_test_logs_dir + "_" + "MotivationQueueWaitingTime.pdf",
                format='pdf', bbox_inches='tight')

    plt.clf()


if __name__ == '__main__':
    run()
    plot_queue_waiting_time()
