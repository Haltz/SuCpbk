import os
import xml.etree.ElementTree as ET

import matplotlib.pyplot as plt
import numpy as np

# specify the directory to search
directory = '/home/haltz/MQSim/evaluation/Logs'


def get_avg_read_time():
    avg_read_time = {}
    comparison = {}
    # search for all subdirectories
    for subdir in os.listdir(directory):
        subdir_path = os.path.join(directory, subdir)
        if os.path.isdir(subdir_path):
            # check if the workload_scenario_2.xml file exists
            xml_file = os.path.join(subdir_path, 'workload_scenario_2.xml')
            if os.path.exists(xml_file):
                # parse the XML file
                tree = ET.parse(xml_file)
                root = tree.getroot()

                # extract desired values
                read_time = root.find("SSDDevice").find("SSDDevice.HostInterface").find(
                    "SSDDevice.IO_Stream").find("Average_Read_Transaction_Execution_Time").text

                if subdir.endswith("_IRA"):
                    tracename = subdir[:-4]
                    if tracename not in avg_read_time:
                        avg_read_time[tracename] = {}
                    avg_read_time[tracename]['IRA'] = read_time
                elif subdir.endswith("_NoIRA"):
                    tracename = subdir[:-6]
                    if tracename not in avg_read_time:
                        avg_read_time[tracename] = {}
                    avg_read_time[tracename]['NoIRA'] = read_time

    for trace in avg_read_time:
        if 'NoIRA' not in avg_read_time[trace] or 'IRA' not in avg_read_time[trace]:
            continue
        if int(avg_read_time[trace]['NoIRA']) == 0 or int(avg_read_time[trace]['IRA']) == 0:
            continue
        comparison[trace] = [int(avg_read_time[trace]['NoIRA']), int(
            avg_read_time[trace]['IRA'])]
    return comparison


if __name__ == '__main__':
    norm_lat = get_avg_read_time()
    x_values = np.arange(len(norm_lat))
    bar_width = 0.4

    # plot each bar pair for each data item
    # for idx,trace in enumerate(norm_lat.keys()):
    plt.bar(x_values-bar_width/2, 1,
            width=bar_width, align='center', label='w/o IRA')
    plt.bar(x_values+bar_width/2, [norm_lat[trace][1] / norm_lat[trace][0] for trace in norm_lat.keys()],
            width=bar_width, align='center', label='w/ IRA')

    # add x-axis tick labels
    plt.xticks(x_values, labels=norm_lat.keys(), rotation=90)

    # add labels and title
    plt.ylabel('Normalized Average Read Response Time')

    # display the plot
    plt.legend()
    plt.savefig('test.pdf', format='pdf')