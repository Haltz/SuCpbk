import xml.etree.ElementTree as ET
import glob
import threading
import subprocess

traces_dir = '/home/haltz/ssdsim/traces'
scale_test_logs_dir = '/home/haltz/MQSim/evaluation/Logs'
workspace_dir = '/home/haltz/MQSim'


def run_trace(trace_path, IRA_Command_Combination):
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
                if attr.tag == 'IRA_Command_Combination':
                    attr.text = str(1) if IRA_Command_Combination else str(0)

    trace_name = trace_path.split('/')[-1].split('.')[0]
    workload_dir = scale_test_logs_dir + "/" + trace_name + ("_IRA" if IRA_Command_Combination else "_NoIRA")
    workload_xml_path = workload_dir + "/workload.xml"
    ssd_xml_path = workload_dir + "/ssdconfig.xml"

    command = ['mkdir', workload_dir]
    subprocess.call(command)
    tree.write(workload_xml_path)
    ssd_tree.write(ssd_xml_path)

    command = ['/home/haltz/MQSim/MQSim', '-i', ssd_xml_path, '-w', workload_xml_path]
    command_output = subprocess.call(
        command, stdout = open(workload_dir + '/log', 'w'))
    print('Thread {} executed with tracename - {}'.format(
        threading.current_thread().name, trace_name))


if __name__ == '__main__':
    tracefiles = glob.glob('/home/haltz/ssdsim/traces' + '/*.csvascii')
    # tracefiles = ['/home/haltz/ssdsim/traces/prxy_0.csvascii']

    thread_list = []
    
    subprocess.call(['rm', '-rf', scale_test_logs_dir])
    subprocess.call(['mkdir', scale_test_logs_dir])

    ignore_traces = ['src1_0', 'src1_1', 'usr_2', 'proj_1', 'proj_2', 'usr_1', 'prxy_0', 'prxy_1']

    for trace in tracefiles:
        if trace.split('/')[-1].split('.')[0] in ignore_traces:
            print("Ignore trace: " + trace.split('/')[-1].split('.')[0])
            continue

        thread = threading.Thread(target=run_trace, args=(trace, False))
        thread_list.append(thread)
        thread.start()

        thread = threading.Thread(target=run_trace, args=(trace, True))
        thread_list.append(thread)
        thread.start()

    for thread in thread_list:
        thread.join()

    print('All threads joined successfully.')
