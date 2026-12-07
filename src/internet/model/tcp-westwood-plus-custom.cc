// SPDX-License-Identifier: GPL-2.0-only
#include "tcp-westwood-plus-custom.h"
#include "ns3/enum.h"
#include "ns3/simulator.h"
#include <algorithm>
#include <cmath>
#include <limits>
namespace ns3 {
NS_OBJECT_ENSURE_REGISTERED(TcpWestwoodPlusCustom);
namespace {
uint64_t Rate(long double x) {
 if (!(x > 0)) return 0;
 if (x >= static_cast<long double>(std::numeric_limits<uint64_t>::max()))
   return std::numeric_limits<uint64_t>::max();
 return static_cast<uint64_t>(x);
}
uint64_t Bytes(uint64_t segments, uint32_t mss) {
 if (mss && segments > std::numeric_limits<uint64_t>::max()/mss)
   return std::numeric_limits<uint64_t>::max();
 return segments*mss;
}
}
TypeId TcpWestwoodPlusCustom::GetTypeId() {
 static TypeId tid=TypeId("ns3::TcpWestwoodPlusCustom")
 .SetParent<TcpNewReno>().SetGroupName("Internet").AddConstructor<TcpWestwoodPlusCustom>()
 .AddAttribute("FilterType", "RTT-window filter; zero initial history", EnumValue(TUSTIN),
  MakeEnumAccessor<FilterType>(&TcpWestwoodPlusCustom::m_filter),
  MakeEnumChecker(NONE,"None",TUSTIN,"Tustin"))
 .AddTraceSource("EstimatedBW","Filtered delivery rate (bit/s)",
  MakeTraceSourceAccessor(&TcpWestwoodPlusCustom::m_bandwidth),"ns3::TracedValueCallback::DataRate")
 .AddTraceSource("EstimatorEvent","ACK, estimate and threshold events; seconds, bytes, bit/s",
  MakeTraceSourceAccessor(&TcpWestwoodPlusCustom::m_events),"ns3::TcpWestwoodPlusCustom::EstimatorCallback");
 return tid;
}
TcpWestwoodPlusCustom::TcpWestwoodPlusCustom()=default;
TcpWestwoodPlusCustom::TcpWestwoodPlusCustom(const TcpWestwoodPlusCustom& x)
 : TcpNewReno(x),m_filter(x.m_filter) {}
TcpWestwoodPlusCustom::~TcpWestwoodPlusCustom(){CancelMeasurement();}
void TcpWestwoodPlusCustom::DoDispose(){CancelMeasurement();TcpNewReno::DoDispose();}
std::string TcpWestwoodPlusCustom::GetName() const{return "TcpWestwoodPlusCustom";}
Ptr<TcpCongestionOps> TcpWestwoodPlusCustom::Fork(){return CopyObject<TcpWestwoodPlusCustom>(this);}
void TcpWestwoodPlusCustom::CancelMeasurement(){
 m_event.Cancel();m_active=false;m_segments=0;m_stopped=true;
}
uint64_t TcpWestwoodPlusCustom::GetBandwidthBps()const{return m_bandwidth.Get().GetBitRate();}
uint64_t TcpWestwoodPlusCustom::GetSampleBps()const{return m_sample;}
uint64_t TcpWestwoodPlusCustom::GetCreditedSegments()const{return m_segments;} // segment credits; see RTT events for bytes
bool TcpWestwoodPlusCustom::HasPendingMeasurement()const{return m_active;}
void TcpWestwoodPlusCustom::PktsAcked(Ptr<TcpSocketState> tcb,uint32_t n,const Time& rtt){
 // Same positive RTT segment-credit input as the reference (including artificial dupACK credits).
 if (m_stopped || !rtt.IsStrictlyPositive() || rtt==Time::Max()) return;
 m_segments=std::min(std::numeric_limits<uint64_t>::max()-m_segments,static_cast<uint64_t>(n))+m_segments;
 if(!m_active){
   m_active=true;m_interval=rtt;
   m_event=Simulator::Schedule(rtt,&TcpWestwoodPlusCustom::Estimate,this,tcb);
 }
 m_events("ack",tcb,rtt,Bytes(m_segments,tcb->m_segmentSize),m_sample,GetBandwidthBps());
}
void TcpWestwoodPlusCustom::Estimate(Ptr<TcpSocketState> tcb){
 const uint64_t bytes=Bytes(m_segments,tcb->m_segmentSize);
 m_sample=Rate(8.0*bytes/m_interval.GetSeconds());
 DataRate raw(m_sample), filtered(raw);
 if(m_filter==TUSTIN){
   // Match DataRate's intermediate truncation in the ns-3 reference.
   // Ordinary rates use the exact expression; saturated sums use a safe fallback.
   if(m_sample<=std::numeric_limits<uint64_t>::max()-m_previousRaw.GetBitRate())
     filtered=(m_previousFiltered*0.9)+(((raw+m_previousRaw)*0.5)*(1-0.9));
   else filtered=DataRate(Rate(0.9L*m_previousFiltered.GetBitRate()+
                      0.05L*(static_cast<long double>(m_sample)+m_previousRaw.GetBitRate())));
 }
 m_previousRaw=raw;m_previousFiltered=filtered;
 m_segments=0;m_active=false;m_valid=true;
 m_bandwidth=filtered;
 m_events("estimate",tcb,m_interval,bytes,m_sample,GetBandwidthBps());
}
uint32_t TcpWestwoodPlusCustom::GetSsThresh(Ptr<const TcpSocketState> tcb,uint32_t){
 const uint64_t floor=std::min<uint64_t>(2ULL*tcb->m_segmentSize,UINT32_MAX);
 uint32_t result=static_cast<uint32_t>(floor);
 const Time rtt=tcb->m_minRtt;
 if(m_valid && rtt.IsStrictlyPositive() && rtt!=Time::Max()){
   long double bdp=static_cast<long double>(GetBandwidthBps())*rtt.GetSeconds()/8;
   result=static_cast<uint32_t>(std::max<long double>(floor,std::min<long double>(UINT32_MAX,bdp)));
 }
 m_events("threshold",tcb,rtt,0,m_sample,GetBandwidthBps());
 return result;
}
}
