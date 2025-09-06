#ifndef ASCII_TRACE_DEFINITION_H
#define ASCII_TRACE_DEFINITION_H

enum class Trace_Time_Unit { PICOSECOND, NANOSECOND, MICROSECOND};//The unit of arrival times in the input file
#define PicoSecondCoeff  1000000000000	//the coefficient to convert picoseconds to second
#define NanoSecondCoeff  1000000000	//the coefficient to convert nanoseconds to second
#define MicroSecondCoeff  1000000	//the coefficient to convert microseconds to second
// The following constants are used to define the format of MQSim's input trace file
#define ASCIITraceTimeColumn 0
#define ASCIITraceDeviceColumn 1
#define ASCIITraceAddressColumn 2
#define ASCIITraceSizeColumn 3
#define ASCIITraceTypeColumn 4
#define ASCIITraceWriteCode "0"
#define ASCIITraceReadCode "1"
#define ASCIILineDelimiter ' '
#define ASCIIItemsPerLine 5

// The following constants are used to define the format of the SYSTOR (such as 2016021612-LUN0.csv) trace files
// format: 1455591804.325888000,0.004252000,R,0,3773914294272,8704
// format: ts, lat, type, device, address (bytes), size (bytes)
#define SYSTOR_ASCIITraceTimeColumn 0
#define SYSTOR_ASCIITraceDeviceColumn 3
#define SYSTOR_ASCIITraceAddressColumn 4
#define SYSTOR_ASCIITraceSizeColumn 5
#define SYSTOR_ASCIITraceTypeColumn 2
#define SYSTOR_ASCIITraceWriteCode "W"
#define SYSTOR_ASCIITraceReadCode "R"
#define SYSTOR_ASCIILineDelimiter ','
#define SYSTOR_ASCIIItemsPerLine 6

/* For tencent traces. */
// The files are compressed comma-separated text files leveraging "tar" command. The fields in the files are:

// Timestamp,Offset,Size,IOType,VolumeID

//   - Timestamp is the time the I/O was issued.
//     The timestamp is given as a Unix time (seconds since 1/1/1970).       
//   - Offset is the starting offset of the I/O in sectors from the start of the logical virtual volume.
//     1 sector = 512 bytes
//   - Size is the transfer size of the I/O request in sectors.
//   - IOType is "Read(0)", "Write(1)".
//   - VolumeID is the ID number of a CVV.

#define Tencent_ASCIITraceTimeColumn 0
#define Tencent_ASCIITraceDeviceColumn 4
#define Tencent_ASCIITraceAddressColumn 1
#define Tencent_ASCIITraceSizeColumn 2
#define Tencent_ASCIITraceTypeColumn 3
#define Tencent_ASCIITraceWriteCode "1"
#define Tencent_ASCIITraceReadCode "0"
#define Tencent_ASCIILineDelimiter ','
#define Tencent_ASCIIItemsPerLine 5

#endif // !ASCII_TRACE_DEFINITION_H
