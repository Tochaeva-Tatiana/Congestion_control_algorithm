// SPDX-License-Identifier: GPL-2.0-only
#ifndef TCP_WESTWOOD_PLUS_CUSTOM_H
#define TCP_WESTWOOD_PLUS_CUSTOM_H
#include "tcp-congestion-ops.h"
#include "ns3/data-rate.h"
#include "ns3/event-id.h"
#include "ns3/traced-value.h"
#include "ns3/traced-callback.h"
namespace ns3 {
/** RTT-window Westwood+, using the local socket's segment-credit semantics.
 * Fork creates a fresh estimator; no pending event or measurements cross connections.
 */
class TcpWestwoodPlusCustom : public TcpNewReno {
public:
 static TypeId GetTypeId();
 enum FilterType { NONE, TUSTIN };
 TcpWestwoodPlusCustom();
 TcpWestwoodPlusCustom(const TcpWestwoodPlusCustom& other);
 ~TcpWestwoodPlusCustom() override;
 std::string GetName() const override;
 void PktsAcked(Ptr<TcpSocketState>, uint32_t, const Time&) override;
 uint32_t GetSsThresh(Ptr<const TcpSocketState>, uint32_t) override;
 Ptr<TcpCongestionOps> Fork() override;
 void CancelMeasurement();
 uint64_t GetBandwidthBps() const;
 uint64_t GetSampleBps() const;
 uint64_t GetCreditedSegments() const;
 bool HasPendingMeasurement() const;
protected:
 void DoDispose() override;
private:
 void Estimate(Ptr<TcpSocketState>);
 FilterType m_filter{TUSTIN};
 TracedValue<DataRate> m_bandwidth{DataRate(0)};
 DataRate m_previousRaw{0};
 DataRate m_previousFiltered{0};
 uint64_t m_segments{0};
 uint64_t m_sample{0};
 bool m_valid{false};
 bool m_active{false};
 bool m_stopped{false};
 Time m_interval{Seconds(0)};
 EventId m_event;
 // kind, tcb, RTT argument/window, credited bytes, raw bps, filtered bps
 TracedCallback<std::string, Ptr<const TcpSocketState>, Time, uint64_t, uint64_t, uint64_t> m_events;
};
}
#endif
