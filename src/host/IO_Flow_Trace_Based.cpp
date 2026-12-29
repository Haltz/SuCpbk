#include "IO_Flow_Trace_Based.h"
#include "../utils/StringTools.h"
#include "ASCII_Trace_Definition.h"
#include "../utils/DistributionTypes.h"

#include "Device_Parameter_Set.h"

namespace Host_Components
{
const bool REPLAY_STALL = false;
IO_Flow_Trace_Based::IO_Flow_Trace_Based(const sim_object_id_type &name, uint16_t flow_id, LHA_type start_lsa_on_device, LHA_type end_lsa_on_device, uint16_t io_queue_id,
										 uint16_t nvme_submission_queue_size, uint16_t nvme_completion_queue_size, IO_Flow_Priority_Class::Priority priority_class, double initial_occupancy_ratio,
										 std::string trace_file_path, Trace_Time_Unit time_unit, unsigned int total_replay_count, unsigned int percentage_to_be_simulated,
										 HostInterface_Types SSD_device_type, PCIe_Root_Complex *pcie_root_complex, SATA_HBA *sata_hba,
										 bool enabled_logging, sim_time_type logging_period, std::string logging_file_path) : IO_Flow_Base(name, flow_id, start_lsa_on_device, end_lsa_on_device, io_queue_id, nvme_submission_queue_size, nvme_completion_queue_size, priority_class, 0, initial_occupancy_ratio, 0, SSD_device_type, pcie_root_complex, sata_hba, enabled_logging, logging_period, logging_file_path),
																															  trace_file_path(trace_file_path), time_unit(time_unit), total_replay_no(total_replay_count), percentage_to_be_simulated(percentage_to_be_simulated),
																															  total_requests_in_file(0), time_offset(0)
{
	if (percentage_to_be_simulated > 100)
	{
		percentage_to_be_simulated = 100;
		PRINT_MESSAGE("Bad value for percentage of trace file! It is set to 100 % ");
	}
}

IO_Flow_Trace_Based::~IO_Flow_Trace_Based()
{
}

Host_IO_Request *IO_Flow_Trace_Based::Generate_next_request()
{
	if (current_trace_line.size() == 0 || STAT_generated_request_count >= total_requests_to_be_generated)
	{
		return NULL;
	}

	Host_IO_Request *request = new Host_IO_Request;
	if (Is_write_type_from_line(current_trace_line))
	{
		request->Type = Host_IO_Request_Type::WRITE;
		STAT_generated_write_request_count++;
	}
	else
	{
		request->Type = Host_IO_Request_Type::READ;
		STAT_generated_read_request_count++;
	}

	char *pEnd;
	request->LBA_count = get_size_from_line(current_trace_line);
	request->Start_LBA = get_address_from_line(current_trace_line);
	if (request->Start_LBA <= (end_lsa_on_device - start_lsa_on_device))
	{
		request->Start_LBA += start_lsa_on_device;
	}
	else
	{
		request->Start_LBA = start_lsa_on_device + request->Start_LBA % (end_lsa_on_device - start_lsa_on_device);
	}

	/* Simulator->Time() is the event registeration time. */
	request->Arrival_time = Simulator->Time();
	trace_bandwidth.account(uint64_t(request->LBA_count) * SECTOR_SIZE_IN_BYTE);
	STAT_generated_request_count++;

	return request;
}

void IO_Flow_Trace_Based::NVMe_consume_io_request(Completion_Queue_Entry *io_request)
{
	IO_Flow_Base::NVMe_consume_io_request(io_request);
	IO_Flow_Base::NVMe_update_and_submit_completion_queue_tail();
}

void IO_Flow_Trace_Based::SATA_consume_io_request(Host_IO_Request *io_request)
{
	IO_Flow_Base::SATA_consume_io_request(io_request);
}

sim_time_type IO_Flow_Trace_Based::get_timestamp_from_line(const std::vector<std::string> &line)
{
	if (!REPLAY_STALL) return 0;
	if (TraceFormat == "SYSTOR") { // The traces are raw traces.
		double ts = std::strtod(line[SYSTOR_ASCIITraceTimeColumn].c_str(), NULL);
		return (sim_time_type)(ts * NanoSecondCoeff) - trace_first_timestamp; // nanosecond
	} else if (TraceFormat == "MSRC" || TraceFormat == "ALIBLOCK") { // The traces are pre-processed traces.
		return std::strtoull(line[ASCIITraceTimeColumn].c_str(), NULL, 10) - trace_first_timestamp;
	} else if (TraceFormat == "Tencent") {
		return std::strtoull(line[Tencent_ASCIITraceTimeColumn].c_str(), NULL, 10) * 1000 * 1000 * 1000 - trace_first_timestamp; // Tencent trace is in second
	} else {
		PRINT_ERROR("Unknown trace format: " << TraceFormat)
	}
}

unsigned long long IO_Flow_Trace_Based::get_address_from_line(const std::vector<std::string> &line)
{
	if (TraceFormat == "SYSTOR") { // The traces are raw traces.
		return std::strtoull(line[SYSTOR_ASCIITraceAddressColumn].c_str(), NULL, 0) / SECTOR_SIZE_IN_BYTE;
	} else if (TraceFormat == "MSRC" || TraceFormat == "ALIBLOCK") { // The traces are pre-processed traces.
		// MSRC and ALIBLOCK traces are in 512B sector size.
		return std::strtoull(line[ASCIITraceAddressColumn].c_str(), NULL, 0) / SECTOR_SIZE_NO_512BYTE;
	} else if (TraceFormat == "Tencent") {
		return std::strtoull(line[Tencent_ASCIITraceAddressColumn].c_str(), NULL, 0);
	} else {
		PRINT_ERROR("Unknown trace format: " << TraceFormat)
	}
}

unsigned long long IO_Flow_Trace_Based::get_size_from_line(const std::vector<std::string> &line)
{
	if (TraceFormat == "SYSTOR") { // The traces are raw traces.
		return std::strtoull(line[SYSTOR_ASCIITraceSizeColumn].c_str(), NULL, 0) / SECTOR_SIZE_IN_BYTE;
	} else if (TraceFormat == "MSRC" || TraceFormat == "ALIBLOCK") { // The traces are pre-processed traces.
		// MSRC and ALIBLOCK traces are in 512B sector size.
		return std::strtoull(line[ASCIITraceSizeColumn].c_str(), NULL, 0) / SECTOR_SIZE_NO_512BYTE;
	} else if (TraceFormat == "Tencent") {
		return std::strtoull(line[Tencent_ASCIITraceSizeColumn].c_str(), NULL, 0);
	} else {
		PRINT_ERROR("Unknown trace format: " << TraceFormat)
	}
}

bool IO_Flow_Trace_Based::Is_write_type_from_line(const std::vector<std::string> &line)
{
	if (TraceFormat == "SYSTOR") { // The traces are raw traces.
		return line[SYSTOR_ASCIITraceTypeColumn].compare(SYSTOR_ASCIITraceWriteCode) == 0;
	} else if (TraceFormat == "MSRC" || TraceFormat == "ALIBLOCK") { // The traces are pre-processed traces.
		return line[ASCIITraceTypeColumn].compare(ASCIITraceWriteCode) == 0;
	} else if (TraceFormat == "Tencent") {
		return line[Tencent_ASCIITraceTypeColumn].compare(Tencent_ASCIITraceWriteCode) == 0;
	} else {
		PRINT_ERROR("Unknown trace format: " << TraceFormat)
	}
}

char IO_Flow_Trace_Based::get_delimiter_of_trace()
{
	if (TraceFormat == "SYSTOR") { // The traces are raw traces.
		return SYSTOR_ASCIILineDelimiter;
	} else if (TraceFormat == "MSRC" || TraceFormat == "ALIBLOCK") { // The traces are pre-processed traces.
		return ASCIILineDelimiter;
	} else if (TraceFormat == "Tencent") {
		return Tencent_ASCIILineDelimiter;
	} else {
		PRINT_ERROR("Unknown trace format: " << TraceFormat)
	}
}

int IO_Flow_Trace_Based::get_line_items_size_of_trace()
{
	if (TraceFormat == "SYSTOR") { // The traces are raw traces.
		return SYSTOR_ASCIIItemsPerLine;
	} else if (TraceFormat == "MSRC" || TraceFormat == "ALIBLOCK") { // The traces are pre-processed traces.
		return ASCIIItemsPerLine;
	} else if (TraceFormat == "Tencent") { // The traces are pre-processed traces.
		return Tencent_ASCIIItemsPerLine;
	} else {
		PRINT_ERROR("Unknown trace format: " << TraceFormat)
	}
}

void IO_Flow_Trace_Based::Start_simulation()
{
	IO_Flow_Base::Start_simulation();
	std::string trace_line;
	char *pEnd;

	trace_file.open(trace_file_path, std::ios::in);
	if (!trace_file.is_open())
	{
		PRINT_ERROR("Error while opening input trace file: " << trace_file_path)
	}
	PRINT_MESSAGE("Investigating input trace file: " << trace_file_path);

	Trace_Bandwidth scan_clock(trace_bandwidth.mbps());
	sim_time_type last_request_arrival_time = 0;
	uint64_t wops = 0, wsize = 0, rops = 0, rsize = 0, maxlba = 0, minlba = UINT64_MAX;
	while (std::getline(trace_file, trace_line))
	{
		Utils::Helper_Functions::Remove_cr(trace_line);
		current_trace_line.clear();
		Utils::Helper_Functions::Tokenize(trace_line, get_delimiter_of_trace(), current_trace_line);
		if (current_trace_line.size() != get_line_items_size_of_trace())
		{
			break;
		}
		total_requests_in_file++;
		sim_time_type prev_time = last_request_arrival_time;
		if (scan_clock.mbps()) {
			last_request_arrival_time = scan_clock.time_ns();
			scan_clock.account(get_size_from_line(current_trace_line) * SECTOR_SIZE_IN_BYTE);
		} else {
			last_request_arrival_time = get_timestamp_from_line(current_trace_line) / IntensivenessFactor;
		}
		if (last_request_arrival_time < prev_time)
		{
			// PRINT_ERROR("Unexpected request arrival time: " << last_request_arrival_time << "\nMQSim expects request arrival times to be monotonically increasing in the input trace!")
			// FIXME: The trace is not monotonically increasing. This is a bug in the trace. We should fix the trace.
			last_request_arrival_time = prev_time + 1;
		}
		if (Is_write_type_from_line(current_trace_line))
		{
			wops++;
			wsize += get_size_from_line(current_trace_line);
		}
		else
		{
			rops++;
			rsize += get_size_from_line(current_trace_line);
		}
		maxlba = std::max(maxlba, (uint64_t)(get_address_from_line(current_trace_line) + get_size_from_line(current_trace_line)));
		minlba = std::min(minlba, (uint64_t)get_address_from_line(current_trace_line));
	}

	trace_file.close();
	PRINT_MESSAGE("Trace file: " << trace_file_path << " seems healthy");

	uint64_t footprint = maxlba;
	if (TraceFormat == "SYSTOR") { // The traces are raw traces.
		footprint *= SECTOR_SIZE_IN_BYTE;
		rsize *= SECTOR_SIZE_IN_BYTE;
		wsize *= SECTOR_SIZE_IN_BYTE;
	} else if (TraceFormat == "MSRC" || TraceFormat == "ALIBLOCK") { // The traces are pre-processed traces.
		footprint *= SECTOR_SIZE_IN_BYTE;
		rsize *= SECTOR_SIZE_IN_BYTE;
		wsize *= SECTOR_SIZE_IN_BYTE;
	} else if (TraceFormat == "Tencent") {
		footprint *= SECTOR_SIZE_IN_BYTE;
		rsize *= SECTOR_SIZE_IN_BYTE;
		wsize *= SECTOR_SIZE_IN_BYTE;
		WARN("Notice Tencent traces' req timestamps are not sorted. Please sort the requests.");
	} else {
		PRINT_ERROR("Unknown trace format: " << TraceFormat)
	}
	PRINT_MESSAGE("rops: " << rops << " wops: " << wops << " ops: " << rops + wops << std::endl << "read size (GiB): " << rsize / (double)(1 << 30) << " write size (GiB): " << wsize / (double)(1 << 30) << " size (GiB): " << (rsize + wsize) / (double)(1 << 30) << std::endl << "read ops ratio: " << (double)rops / (double)(rops + wops) << " read size ratio: " << (double)rsize / (double)(rsize + wsize) << " op avg size (KiB): " << ((double)(rsize + wsize) / (1 << 10) / (rops + wops)) << std::endl);
	PRINT_MESSAGE("Footprint (GiB): " << footprint / (double)(1 << 30) << " Start Offset (GiB): " << (minlba * SECTOR_SIZE_IN_BYTE) / (double)(1 << 30));

	if (total_replay_no == 1)
	{
		total_requests_to_be_generated = (int)(((double)percentage_to_be_simulated / 100) * total_requests_in_file);
	}
	else
	{
		total_requests_to_be_generated = total_requests_in_file * total_replay_no;
	}

	trace_file.open(trace_file_path);
	current_trace_line.clear();
	std::getline(trace_file, trace_line);
	Utils::Helper_Functions::Remove_cr(trace_line);
	Utils::Helper_Functions::Tokenize(trace_line, get_delimiter_of_trace(), current_trace_line);

	trace_first_timestamp = get_timestamp_from_line(current_trace_line);
	StartSimulationTimeStamp = trace_bandwidth.mbps() ? 0 : get_timestamp_from_line(current_trace_line) / IntensivenessFactor;
	Simulator->Register_sim_event(StartSimulationTimeStamp, this);
}

void IO_Flow_Trace_Based::Validate_simulation_config()
{
}

void IO_Flow_Trace_Based::Execute_simulator_event(MQSimEngine::Sim_Event *)
{
	Host_IO_Request *request = Generate_next_request();
	if (request != NULL)
	{
		if (WARM_TARCE && request->Type == Host_IO_Request_Type::READ) {
			request->Type = Host_IO_Request_Type::WRITE;
			Submit_io_request(request);
		} else if (!WARM_TARCE) {
			Submit_io_request(request);
		}
	}

	if (STAT_generated_request_count < total_requests_to_be_generated)
	{
		std::string trace_line;
		if (std::getline(trace_file, trace_line))
		{
			Utils::Helper_Functions::Remove_cr(trace_line);
			current_trace_line.clear();
			Utils::Helper_Functions::Tokenize(trace_line, get_delimiter_of_trace(), current_trace_line);
		}
		else
		{
			trace_file.close();
			trace_file.open(trace_file_path);
			replay_counter++;
			time_offset = Simulator->Time();
			std::getline(trace_file, trace_line);
			Utils::Helper_Functions::Remove_cr(trace_line);
			current_trace_line.clear();
			Utils::Helper_Functions::Tokenize(trace_line, get_delimiter_of_trace(), current_trace_line);
			PRINT_MESSAGE("* Replay round " << replay_counter << "of " << total_replay_no << " started  for" << ID())
		}
		char *pEnd;
		const auto next_time = trace_bandwidth.mbps() ? trace_bandwidth.time_ns()
			: time_offset + get_timestamp_from_line(current_trace_line) / IntensivenessFactor;
		Simulator->Register_sim_event(next_time, this);
	} else {
		Device_Parameter_Set::SimulationEnd = true;
	}
}

void IO_Flow_Trace_Based::Get_statistics(Utils::Workload_Statistics &stats, LPA_type (*Convert_host_logical_address_to_device_address)(LHA_type lha))
{
	stats.Type = Utils::Workload_Type::TRACE_BASED;
	stats.Stream_id = io_queue_id - 1; //In MQSim, there is a simple relation between stream id and the io_queue_id of NVMe
	stats.Min_LHA = start_lsa_on_device;
	stats.Max_LHA = end_lsa_on_device;
	for (int i = 0; i < MAX_ARRIVAL_TIME_HISTOGRAM + 1; i++)
	{
		stats.Write_arrival_time.push_back(0);
		stats.Read_arrival_time.push_back(0);
	}
	for (int i = 0; i < MAX_REQSIZE_HISTOGRAM_ITEMS + 1; i++)
	{
		stats.Write_size_histogram.push_back(0);
		stats.Read_size_histogram.push_back(0);
	}
	stats.Total_generated_requests = 0;
	stats.Total_accessed_lbas = 0;

	std::ifstream trace_file_temp;
	trace_file_temp.open(trace_file_path, std::ios::in);
	if (!trace_file_temp.is_open())
	{
		PRINT_ERROR("Error while opening the input trace file!")
	}

	std::string trace_line;
	char *pEnd;
	Trace_Bandwidth scan_clock(trace_bandwidth.mbps());
	sim_time_type last_request_arrival_time = 0;
	sim_time_type sum_inter_arrival = 0;
	uint64_t sum_request_size = 0;
	std::vector<std::string> line_splitted;
	while (std::getline(trace_file_temp, trace_line))
	{
		Utils::Helper_Functions::Remove_cr(trace_line);
		line_splitted.clear();
		Utils::Helper_Functions::Tokenize(trace_line, get_delimiter_of_trace(), line_splitted);
		if (line_splitted.size() != get_line_items_size_of_trace())
		{
			break;
		}
		sim_time_type prev_time = last_request_arrival_time;
		if (scan_clock.mbps()) {
			last_request_arrival_time = scan_clock.time_ns();
			scan_clock.account(get_size_from_line(line_splitted) * SECTOR_SIZE_IN_BYTE);
		} else {
			last_request_arrival_time = get_timestamp_from_line(line_splitted) / IntensivenessFactor;
		}
		if (last_request_arrival_time < prev_time)
		{
			// PRINT_ERROR("Unexpected request arrival time: " << last_request_arrival_time << "\nMQSim expects request arrival times to be monotonic increasing in the input trace!")
			// FIXME: The trace is not monotonic increasing. This is a bug in the trace. We should fix the trace.
			last_request_arrival_time = prev_time + 1;
		}
		sim_time_type diff = (last_request_arrival_time - prev_time) / 1000; //The arrival rate histogram is stored in the microsecond unit
		sum_inter_arrival += last_request_arrival_time - prev_time;

		unsigned int LBA_count = get_size_from_line(line_splitted);
		sum_request_size += LBA_count;
		LHA_type start_LBA = get_address_from_line(line_splitted);
		if (start_LBA <= (end_lsa_on_device - start_lsa_on_device))
		{
			start_LBA += start_lsa_on_device;
		}
		else
		{
			start_LBA = start_lsa_on_device + start_LBA % (end_lsa_on_device - start_lsa_on_device);
		}
		LHA_type end_LBA = start_LBA + LBA_count - 1;
		if (end_LBA > end_lsa_on_device)
		{
			end_LBA = start_lsa_on_device + (end_LBA - end_lsa_on_device) - 1;
		}

		auto start_lpa = Convert_host_logical_address_to_device_address(start_LBA);
		auto end_lpa = Convert_host_logical_address_to_device_address(end_LBA);
		if (LBA_count > 0) {
			for (; start_lpa <= end_lpa; start_lpa++) {
				stats.Total_accessed_lbas++;
				if (Is_write_type_from_line(line_splitted)) {
					stats.write_lpas.push_back(start_lpa);
				}
			}
		}

		// Deprecated: Address access pattern statistics

		//Request size statistics
		if (Is_write_type_from_line(line_splitted))
		{
			if (diff < MAX_ARRIVAL_TIME_HISTOGRAM)
			{
				stats.Write_arrival_time[diff]++;
			}
			else
			{
				stats.Write_arrival_time[MAX_ARRIVAL_TIME_HISTOGRAM]++;
			}

			if (LBA_count < MAX_REQSIZE_HISTOGRAM_ITEMS)
			{
				stats.Write_size_histogram[LBA_count]++;
			}
			else
			{
				stats.Write_size_histogram[MAX_REQSIZE_HISTOGRAM_ITEMS]++;
			}
		}
		else
		{
			if (diff < MAX_ARRIVAL_TIME_HISTOGRAM)
			{
				stats.Read_arrival_time[diff]++;
			}
			else
			{
				stats.Read_arrival_time[MAX_ARRIVAL_TIME_HISTOGRAM]++;
			}

			if (LBA_count < MAX_REQSIZE_HISTOGRAM_ITEMS)
			{
				stats.Read_size_histogram[LBA_count]++;
			}
			else
			{
				stats.Read_size_histogram[(unsigned int)MAX_REQSIZE_HISTOGRAM_ITEMS]++;
			}
		}
		stats.Total_generated_requests++;
	}
	trace_file_temp.close();
	stats.Average_request_size_sector = (unsigned int)(sum_request_size / stats.Total_generated_requests);
	stats.Average_inter_arrival_time_nano_sec = sum_inter_arrival / stats.Total_generated_requests;

	stats.Initial_occupancy_ratio = initial_occupancy_ratio;
	stats.Replay_no = total_replay_no;
}
} // namespace Host_Components