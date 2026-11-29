from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "dac_plots"))
from tail_response import parse_tailresp_from_xml


class TailResponseTest(unittest.TestCase):
    def parse(self, fields):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "scenario.xml"
            path.write_text(f"<Results><Host><Host.IO_Flow>{fields}</Host.IO_Flow></Host></Results>")
            return parse_tailresp_from_xml(path)

    def test_exact_nanoseconds_take_precedence_over_sparse_cdf(self):
        fields = "<Serviced_Request_Count>10001</Serviced_Request_Count>"
        for name, ns in [("P90", 9001), ("P95", 9501), ("P99", 9901), ("P999", 9991)]:
            fields += f"<Device_Response_Time_{name}_ns>{ns}</Device_Response_Time_{name}_ns>"
        fields += "<Latency_CDF>1.001,0.98;99.999,1;</Latency_CDF>"
        self.assertEqual(self.parse(fields), (0.009001, 0.009501, 0.009901, 0.009991))

    def test_legacy_cdf_requires_regeneration(self):
        with self.assertRaisesRegex(ValueError, "regenerate"):
            self.parse("<Latency_CDF>1.001,0.98;99.999,1;</Latency_CDF>")

    def test_empty_flow(self):
        with self.assertRaisesRegex(ValueError, "no completed"):
            self.parse("<Serviced_Request_Count>0</Serviced_Request_Count>")


if __name__ == "__main__":
    unittest.main()
