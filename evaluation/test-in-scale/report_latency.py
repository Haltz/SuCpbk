#!/bin/python3
import matplotlib.pyplot as plt
from typing import List


def report_latency(fpaths: List[str], figpath: str):
    for fpath in fpaths:
        xaxis = []
        yaxis = []
        with open(fpath, "r") as freader:
            for idx, l in enumerate(freader.readlines()):
                if idx == 0:
                    continue
                # timestamp (second)
                xaxis.append(float(l.split()[0]) / (1000 * 1000))
                yaxis.append(float(l.split()[1]) / (1000))  # latency (us), /1000 = ms
        sta, end = 0, -1
        plt.plot(xaxis[sta:end], yaxis[sta:end], label=fpath.split("/")[-2])
    plt.legend()
    plt.savefig(figpath, format="pdf")


if __name__ == "__main__":
    latency_log = ['/home/haltz/MQSim/evaluation/Logs/1/ssdtrace-01_IMP_NoLITA_NoRAIN/workload.IO_Flow.No_0.log', '/home/haltz/MQSim/evaluation/Logs/1/ssdtrace-01_IMP_NoLITA_RAIN/workload.IO_Flow.No_0.log']
    pdf_output = "/home/haltz/MQSim/evaluation/dev/workload.IO_Flow.No_0.pdf"
    report_latency(latency_log, pdf_output)
