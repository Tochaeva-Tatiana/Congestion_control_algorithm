// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "ns3/tcp-socket-base.h"
#include "ns3/tcp-westwood-plus-custom.h"
#include "ns3/tcp-westwood-plus.h"
#include "ns3/simulator.h"
#include <fstream>
#include <iomanip>

namespace ns3 {
// Store socket values as numbers. No event classification or result validation.
class ExperimentData {
    std::ofstream m_file;
    uint32_t m_cwnd{0}, m_ssthresh{0}, m_inflight{0};
    double m_rtt{0};
    uint64_t m_bandwidth{0}, m_previousReceived{0};
    Time m_previousTime{Seconds(0)};
public:
    void Open(const std::string& filename) {
        m_file.open(filename);
        m_file << "time_s,cwnd_bytes,ssthresh_bytes,bytes_in_flight,rtt_s,estimated_bandwidth_bps,received_bytes,goodput_bps\n";
        m_file << std::setprecision(17);
        m_previousTime = Simulator::Now();
    }
    void Cwnd(uint32_t, uint32_t value) { m_cwnd = value; }
    void Threshold(uint32_t, uint32_t value) { m_ssthresh = value; }
    void InFlight(uint32_t, uint32_t value) { m_inflight = value; }
    void Rtt(Time, Time value) { m_rtt = value.GetSeconds(); }
    void Bandwidth(DataRate, DataRate value) { m_bandwidth = value.GetBitRate(); }
    void Attach(Ptr<TcpSocketBase> socket, Ptr<TcpCongestionOps> algorithm) {
        socket->TraceConnectWithoutContext("CongestionWindow", MakeCallback(&ExperimentData::Cwnd, this));
        socket->TraceConnectWithoutContext("SlowStartThreshold", MakeCallback(&ExperimentData::Threshold, this));
        socket->TraceConnectWithoutContext("BytesInFlight", MakeCallback(&ExperimentData::InFlight, this));
        socket->TraceConnectWithoutContext("RTT", MakeCallback(&ExperimentData::Rtt, this));
        if (DynamicCast<TcpWestwoodPlusCustom>(algorithm) || DynamicCast<TcpWestwoodPlus>(algorithm))
            algorithm->TraceConnectWithoutContext("EstimatedBW", MakeCallback(&ExperimentData::Bandwidth, this));
    }
    void Sample(uint64_t receivedBytes) {
        const Time now = Simulator::Now();
        const double seconds = (now - m_previousTime).GetSeconds();
        const double goodput = seconds > 0 ? 8.0 * (receivedBytes - m_previousReceived) / seconds : 0;
        m_file << now.GetSeconds() << ',' << m_cwnd << ',' << m_ssthresh << ','
               << m_inflight << ',' << m_rtt << ',' << m_bandwidth << ','
               << receivedBytes << ',' << goodput << '\n';
        m_previousTime = now;
        m_previousReceived = receivedBytes;
    }
    void Close() { m_file.close(); }
};
}
