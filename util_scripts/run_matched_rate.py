#!/usr/bin/env python3
"""Measure uncapped SG throughput and replay the same trace under SG and SC at a common rate."""
import argparse
import csv
from decimal import Decimal
from pathlib import Path
import subprocess
import xml.etree.ElementTree as ET


def limit_mbps(completed_bytes, duration_ns):
    """Use decimal MB/s and integer arithmetic, including at exact step boundaries."""
    if completed_bytes <= 0 or duration_ns <= 0:
        raise ValueError("SG must complete a nonempty, positive-duration replay")
    rate = (completed_bytes * 1000 // duration_ns) // 100 * 100
    if rate < 100:
        raise ValueError("SG is below 100 MB/s; zero would disable pacing")
    return rate


def read_flow(filename, limit):
    doc = ET.parse(filename)
    flows = doc.findall("Host/Host.IO_Flow")
    if len(flows) != 1:
        raise ValueError("Expected a single trace-based flow")
    flow = flows[0]

    def integer(name):
        value = Decimal(flow.findtext(name))
        if value != int(value):
            raise ValueError(f"Noninteger {name}")
        return int(value)

    count = integer("Serviced_Request_Count")
    total = integer("Bytes_Transferred")
    elapsed = integer("Simulator.EndTime") - integer("Simulator.StartTime")
    if not count or elapsed <= 0 or total <= 0 or count != integer("Request_Count"):
        raise ValueError(f"Empty or incomplete replay in {filename}")
    if count != integer("Read_Request_Count") + integer("Write_Request_Count"):
        raise ValueError("Request count mismatch")
    if int(flow.findtext("Trace_Bandwidth_MBps", "0")) != limit:
        raise ValueError("Wrong limit in result. Rebuild MQSim with trace pacing support.")
    if limit and integer("Trace_Offered_Duration_ns") != total * 1000 // limit:
        raise ValueError("Arrival clock does not match the modeled bytes")
    row = dict(limit_MBps=limit, requests=count, reads=integer("Read_Request_Count"),
               writes=integer("Write_Request_Count"), modeled_bytes=total,
               duration_ns=elapsed, achieved_MBps=round(total * 1000 / elapsed, 6),
               completed_IOPS=round(count * 1e9 / elapsed, 6))
    for p in ("P99", "P999"):
        row[f"device_{p}_ms"] = integer(f"Device_Response_Time_{p}_ns") / 1e6
    return row


def invoke(binary, config, workload, destination, rate):
    xml = ET.parse(workload)
    traces = xml.findall("./IO_Scenario/IO_Flow_Parameter_Set_Trace_Based")
    if len(xml.findall("./IO_Scenario")) != 1 or len(traces) != 1 or len(xml.find("./IO_Scenario")) != 1:
        raise ValueError("Supply one scenario with one trace flow")
    flow = traces[0]
    path = Path(flow.findtext("File_Path"))
    if not path.is_file():
        raise FileNotFoundError(f"{path} (relative trace paths use the current directory)")
    for tag, value in (("Trace_Bandwidth_MBps", rate), ("IntensivenessFactor", 1)):
        items = flow.findall(tag)
        if len(items) > 1:
            raise ValueError(f"Repeated {tag}")
        node = items[0] if items else ET.SubElement(flow, tag)
        node.text = str(value)
    destination.mkdir()
    trace = destination / "workload.xml"
    device = destination / "ssdconfig.xml"
    xml.write(trace)
    device.write_bytes(config.read_bytes())
    with (destination / "log").open("wb") as log:
        subprocess.run([str(binary.resolve()), "-i", str(device), "-w", str(trace)],
                       check=True, stdin=subprocess.DEVNULL, stdout=log,
                       stderr=subprocess.STDOUT)
    return read_flow(destination / "workload_scenario_1.xml", rate)


def validate_devices(sg, sc):
    def values(file):
        return {el.tag: (el.text or "").strip() for el in ET.parse(file).iter() if not len(el)}
    a, b = values(sg), values(sc)
    if a.get("Use_Copyback_for_GC", "").lower() not in ("0", "false") or b.get("Use_Copyback_for_GC", "").lower() not in ("1", "true"):
        raise ValueError("Configure conventional GC for SG and copyback for SC")
    for k in set(a) | set(b):
        if k not in ("Use_Copyback_for_GC", "Copyback_Threshold") and a.get(k) != b.get(k):
            raise ValueError(f"SG and SC differ in {k}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--simulator", type=Path, default=Path("MQSim"))
    for key in ("sg", "sc", "workload", "output"):
        parser.add_argument("--" + key, required=True, type=Path)
    args = parser.parse_args()
    validate_devices(args.sg, args.sc)
    args.output.mkdir(parents=True, exist_ok=False)
    baseline = invoke(args.simulator, args.sg, args.workload, args.output / "baseline_SG", 0)
    rate = limit_mbps(baseline["modeled_bytes"], baseline["duration_ns"])
    print(f"SG {baseline['achieved_MBps']:.3f} MB/s. Both schemes will use {rate} MB/s.", flush=True)
    rows = {"baseline_SG": baseline}
    for name, device in (("SG", args.sg), ("SC", args.sc)):
        result = invoke(args.simulator, device, args.workload, args.output / name, rate)
        if any(result[k] != baseline[k] for k in ("requests", "reads", "writes", "modeled_bytes")):
            raise ValueError(f"{name} did not replay the same requests as the baseline")
        rows[name] = result
    with (args.output / "results.csv").open("w", newline="") as output:
        writer = csv.DictWriter(output, fieldnames=["scheme", *baseline])
        writer.writeheader()
        for name, values in rows.items():
            writer.writerow(dict(scheme=name, **values))
    for field in ("device_P99_ms", "device_P999_ms"):
        base = rows["SG"][field]
        value = rows["SC"][field]
        reduction = f"{100 * (1 - value / base):+.3f}%" if base else "undefined"
        print(f"{field} SG {base:.6f}, SC {value:.6f}, reduction {reduction}")


if __name__ == "__main__":
    main()
