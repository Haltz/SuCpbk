"""Read nearest-rank host response times from MQSim flow results."""

import xml.etree.ElementTree as ET


def parse_tailresp_from_xml(xml_path):
    """Return P90, P95, P99 and P99.9 in milliseconds."""
    flow = ET.parse(xml_path).find("./Host/Host.IO_Flow")
    if flow is None:
        raise ValueError(f"{xml_path}: missing Host.IO_Flow")
    if flow.findtext("Serviced_Request_Count") == "0":
        raise ValueError(f"{xml_path}: no completed host requests")

    tail = []
    for suffix in ("P90", "P95", "P99", "P999"):
        field = f"Device_Response_Time_{suffix}_ns"
        value = flow.findtext(field)
        if value is None:
            raise ValueError(
                f"{xml_path}: missing {field}; regenerate this result with exact host "
                "response-time statistics or recover percentiles from the raw samples"
            )
        tail.append(int(value) / 1_000_000)
    return tuple(tail)
