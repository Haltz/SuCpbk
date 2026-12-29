import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "util_scripts"))
from run_matched_rate import limit_mbps, read_flow, validate_devices


class MatchedRateTests(unittest.TestCase):
    def test_floor(self):
        for measured, limit in [
            (100_000_000, 100), (799_999_999, 700),
            (800_000_000, 800), (800_000_001, 800), (1_465_074_784, 1400),
        ]:
            self.assertEqual(limit_mbps(measured, 10**9), limit)

    def test_refuse_implicit_unlimited(self):
        for count, duration in [(0, 1), (1, 0), (99_999_999, 10**9)]:
            with self.assertRaises(ValueError):
                limit_mbps(count, duration)

    def test_paced_device_percentiles(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "result.xml"
            p.write_text(
                "<R><Host><Host.IO_Flow>"
                "<Request_Count>1000</Request_Count>"
                "<Serviced_Request_Count>1000</Serviced_Request_Count>"
                "<Read_Request_Count>300</Read_Request_Count>"
                "<Write_Request_Count>700</Write_Request_Count>"
                "<Bytes_Transferred>4096000</Bytes_Transferred>"
                "<Simulator.StartTime>0</Simulator.StartTime>"
                "<Simulator.EndTime>6000000</Simulator.EndTime>"
                "<Trace_Bandwidth_MBps>700</Trace_Bandwidth_MBps>"
                "<Trace_Offered_Duration_ns>5851428</Trace_Offered_Duration_ns>"
                "<Device_Response_Time_P99_ns>1250000</Device_Response_Time_P99_ns>"
                "<Device_Response_Time_P999_ns>2500000</Device_Response_Time_P999_ns>"
                "</Host.IO_Flow></Host></R>"
            )
            result = read_flow(p, 700)
            self.assertEqual({k: v for k, v in result.items() if k.endswith("_ms")},
                             {"device_P99_ms": 1.25, "device_P999_ms": 2.5})

    def test_mismatched_devices(self):
        with tempfile.TemporaryDirectory() as d:
            a, b = Path(d)/"sg", Path(d)/"sc"
            a.write_text("<D><Use_Copyback_for_GC>false</Use_Copyback_for_GC><N>2</N></D>")
            b.write_text("<D><Use_Copyback_for_GC>true</Use_Copyback_for_GC><N>3</N></D>")
            with self.assertRaises(ValueError):
                validate_devices(a, b)

    def test_reject_incomplete_replay(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d)/"r.xml"
            p.write_text("<R><Host><Host.IO_Flow><Serviced_Request_Count>1</Serviced_Request_Count>"
                         "<Bytes_Transferred>4096</Bytes_Transferred><Request_Count>2</Request_Count>"
                         "<Simulator.StartTime>0</Simulator.StartTime><Simulator.EndTime>1</Simulator.EndTime>"
                         "</Host.IO_Flow></Host></R>")
            with self.assertRaises(ValueError):
                read_flow(p, 0)


if __name__ == "__main__":
    unittest.main()
