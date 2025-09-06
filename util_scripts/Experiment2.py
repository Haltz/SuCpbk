#!/bin/python3.8.10
import os
import matplotlib.pyplot as plt
from matplotlib import rc
import xml.etree.ElementTree as ET
from dat.msr_cambrigde import (
    msr_cambridge_traces,
    msr_cambridge_trace_postfix,
    msr_cambridge_traces_dir,
    ali_traces,
    ali_traces_dir_postfix,
    ali_traces_dir,
    systor_traces,
    systor_traces_dir_postfix,
    systor_traces_dir,
    tencent_traces,
    tencent_traces_dir_postfix,
    tencent_traces_dir,
    syn_traces,
    syn_traces_dir,
    syn_traces_dir_postfix
)
from BatchRunner import BatchRunner
from cycler import cycler

custom_palette = ['#002c53', '#ffa510', '#0c84c6', '#f74d4d', '#ffbd66', '#2455a4', '#41b7ac']

plt.rcParams['axes.prop_cycle'] = cycler(color=custom_palette)
rc("font", **{"family": "serif", "serif": ["Times New Roman"], "size": 18})

labels = ['Base', 'Regulator']

# Compared Approaches: FIFO, Read-First, Size-First

# Experiment 2: 
output_dir = '/home/huangdong/haltz/MQSim/devlogs-SensitivityCopybackThreshold'

def list_subdirs(dir_path):
    return [
        os.path.join(dir_path, f)
        for f in os.listdir(dir_path)
        if os.path.isdir(os.path.join(dir_path, f))
    ]


def workload_scenarios_xml(dir_path):
    for f in os.listdir(dir_path):
        if f.startswith("workload_scenario_1"):
            return os.path.join(dir_path, f)

if __name__ == "__main__":
    print("Experiment Starts.")
    common = {
        "intensiveness": 1000000000,
        "RLV_SIMP_TC": False,
        "RLVRAIDLayout": False,
        "AsyncIMP": False,
        "QuickTransfer": False,
        "TraceForamt": "MSRC",
        "SchedulerForRequestAlignment": False,
        "Block_No_Per_Plane": 512
    }
    configurations = [
        {**i, **common}
        for i in [
            {
                "run_tag": "SG",
                "Use_Copyback_for_GC": "false",
                "Sector512B_Transfer_Latency" : 320,
                "GC_Ignore_Transfer" : 0,
                "Copyback_Threshold": 0,
                "Use_Cache_Ondie": 0,
            },
            {
                "run_tag": "SC-2",
                "Use_Copyback_for_GC": "true",
                "Sector512B_Transfer_Latency" : 320,
                "GC_Ignore_Transfer" : 0,
                "Copyback_Threshold": 2,
                "Use_Cache_Ondie": 0,
            },
            {
                "run_tag": "SC-4",
                "Use_Copyback_for_GC": "true",
                "Sector512B_Transfer_Latency" : 320,
                "GC_Ignore_Transfer" : 0,
                "Copyback_Threshold": 4,
                "Use_Cache_Ondie": 0,
            },
            # {
            #     "run_tag": "SC-6",
            #     "Use_Copyback_for_GC": "true",
            #     "Sector512B_Transfer_Latency" : 320,
            #     "GC_Ignore_Transfer" : 0,
            #     "Copyback_Threshold": 6,
            #     "Use_Cache_Ondie": 0,
            # },
            # {
            #     "run_tag": "SC-8",
            #     "Use_Copyback_for_GC": "true",
            #     "Sector512B_Transfer_Latency" : 320,
            #     "GC_Ignore_Transfer" : 0,
            #     "Copyback_Threshold": 8,
            #     "Use_Cache_Ondie": 0,
            # },
            # {
            #     "run_tag": "SC-16",
            #     "Use_Copyback_for_GC": "true",
            #     "Sector512B_Transfer_Latency" : 320,
            #     "GC_Ignore_Transfer" : 0,
            #     "Copyback_Threshold": 16,
            #     "Use_Cache_Ondie": 0,
            # },
        ]
    ]

    trace_paths = []
    conf_trace_specific = []

    trace_paths.extend(
        [
            os.path.join(ali_traces_dir, trace + ali_traces_dir_postfix)
            for trace in ali_traces.keys()
        ]
    )
    
    for id, trace in enumerate(ali_traces):
        conf_trace_specific.append(ali_traces[trace])

    trace_paths.extend(
        [
            os.path.join(syn_traces_dir, trace + syn_traces_dir_postfix)
            for trace in syn_traces.keys()
        ]
    )
    
    for id, trace in enumerate(syn_traces):
        conf_trace_specific.append(syn_traces[trace])

    runner = BatchRunner(trace_paths, configurations, conf_trace_specific = conf_trace_specific, seed=2511)
    runner.run_batch(path=output_dir, synthetic=False)
    print("The run is completed.")

    print("Plotting.")
