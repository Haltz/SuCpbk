class TraceParser:
    def __init__(self) -> None:
        self.nrRead = 0
        self.nrWrite = 0
        self.sumSzRead = 0
        self.sumSzWrite = 0
        self.interArriveTime = 0

    def InputTrace(self, trace: str) -> None:
        with open(trace) as r:
            lastTs = 0
            for line in r.readlines():
                [ts, vol, ofst, sz, op] = [int(el) for el in line.split()]
                if op == 0:
                    self.nrWrite += 1
                    self.sumSzWrite += sz
                else:
                    self.nrRead += 1
                    self.sumSzRead += sz
                if lastTs != 0:
                    self.interArriveTime += ts - lastTs
                lastTs = ts

        print("Trace {}".format(trace))
        print("Read Requests {}".format(self.nrRead))
        print("Read AvgSize {}".format(int(self.sumSzRead / self.nrRead)))
        print("Write Requests {}".format(self.nrWrite))
        print("Write AvgSize {}".format(int(self.sumSzWrite / self.nrWrite)))
        print("InterArriveTime {}".format(
            int(self.interArriveTime / (self.nrWrite + self.nrRead))))

        return None


if __name__ == '__main__':
    instance = TraceParser()
    instance.InputTrace('/home/haltz/ssdsim/traces/prn_1.csvascii')
