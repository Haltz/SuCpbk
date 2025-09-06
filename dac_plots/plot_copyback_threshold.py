#!/bin/python3
import os
import matplotlib.pyplot as plt
from matplotlib import rc
import xml.etree.ElementTree as ET
from cycler import cycler

custom_palette = ['#002c53', '#ffa510', '#0c84c6', '#f74d4d', '#2455a4', '#41b7ac', '#ffbd66']

plt.rcParams['axes.prop_cycle'] = cycler(color=custom_palette)
rc("font", **{"family": "serif", "serif": ["Times New Roman"], "size": 18})

labels = ["BASE", "EIR", "ERL", "EFFIR"]

def geometric_mean(values: list):
    product = 1
    for value in values:
        product *= value
    return product ** (1 / len(values))

def bar_plot(data_list: list, labels, legends, path, ylabel):
    # Create a list of indices for the x-axis
    indices = list(range(len(data_list[0]) + 1))
    plt.figure(figsize=(12, 6))
    labels.append("geomean")

    # Width of a bar
    width = 0.8 / len(data_list)

    # base = [data_list[0][i] / data_list[0][i] for i in range(len(data_list[0]))]
    norm = [data_list[1][i] / max(1, data_list[0][i]) for i in range(len(data_list[0]))]

    # Create the bar plots
    for ix in range(len(data_list)):
        yv = [data_list[ix][x] / max(1, data_list[0][x]) for x in range(len(data_list[ix]))]
        yv.append(geometric_mean(yv))
        print(["{}".format(round(y, 3)) for y in yv])
        v = plt.bar(
            [i - width + len(data_list) * ix * width / len(data_list) for i in indices],
            yv,
            width=width,
            label=legends[ix],
        )
        if ix == 0:
            bars = v
            realv = [data_list[ix][x] for x in range(len(data_list[ix]))]
            realv.append(geometric_mean(realv))

    for idx,bar in enumerate(bars):
        yval = bar.get_height()
        realval = realv[idx]
        plt.text(bar.get_x() + bar.get_width()/2, yval, f'{realval:.1f}', ha='center', va='bottom', rotation='vertical')


    # Show the plot
    plt.xticks(
        [i - width + 2 * ix * width / len(data_list) for i in indices],
        labels,
        rotation=90,
        fontsize=24,
    )
    plt.legend(ncol=6, loc="upper center", bbox_to_anchor=(0.5, 1.0))
    plt.ylabel(ylabel)
    plt.ylim(0.5, 1.8)
    plt.tight_layout()
    plt.savefig(path, format="pdf")

    plt.clf()

def parse(xml_path, attrs):
    tree = ET.parse(xml_path)
    root = tree.getroot()
    
    res = root.find(attrs[0])
    for attr in attrs[1:]:
        res = res.find(attr)

    return res.text


def parse_tailresp_from_xml(xml_path):
    tree = ET.parse(xml_path)
    root = tree.getroot()

    rlcdf = root.find("Host").find("Host.IO_Flow").find("Latency_CDF").text
    p90, p95, p99, p999 = 0, 0, 0, 0
    for lat_perc_pair in rlcdf.split(";")[:-1]:
        lat_s, perc_s = lat_perc_pair.split(",")
        lat, perc = float(lat_s) / 1000, float(perc_s)
        if int(perc * 10000) == 9900:
            p99 = lat
        elif int(perc * 10000) == 9990:
            p999 = lat
        elif int(perc * 10000) == 9500:
            p95 = lat
        elif int(perc * 10000) == 9000:
            p90 = lat
    return p90, p95, p99, p999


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


def parse_trace_name_type_from_dirname(dirname):
    postfix = dirname.split("_")[-1]
    return dirname[:-len(postfix) - 1].split('/')[-1], postfix


def get_tailresp(dirs):
    cmp = {}
    for subdir in list_subdirs(dirs):
        xml = workload_scenarios_xml(subdir)
        p90, p95, p99, p999 = parse_tailresp_from_xml(xml)
        tracename, tracetype = parse_trace_name_type_from_dirname(subdir)
        if not tracename in cmp:
            cmp[tracename] = {}
        cmp[tracename][tracetype] = (p90, p95, p99, p999)
    return cmp

def get_attr(dirs, attrs):
    dat = {}
    for subdir in list_subdirs(dirs):
        xml = workload_scenarios_xml(subdir)
        tracename, tracetype = parse_trace_name_type_from_dirname(subdir)
        if not tracename in dat:
            dat[tracename] = {}
        dat[tracename][tracetype] = parse(xml, attrs)
    return dat

if __name__ == "__main__":
    print("Plot ops/s, tail latency.")

    dat = get_attr("./devlogs-SensitivityCopybackThreshold", ["Host", "Host.IO_Flow", "IOPS"])
    fig_path = "./evaluation/dev/DAC_CopybackThreshold.pdf"

    legends = ["SG", "SC-2", "SC-4", "SC-6", "SC-8", "SC-16"]
    traces = ['syn_4KB_w100', 'syn_4KB_w70', 'syn_4KB_w50', 'aliblock_31', 'aliblock_108', 'aliblock_125', 'aliblock_129', 'aliblock_203']

    width = 0.8
    bar_plot(
        [[float(dat[k][label]) for k in traces] for label in legends],
        traces,
        legends,
        fig_path,
        "Norm. OPS/s",
    )
    print("Figure is saved as {}".format(fig_path))
