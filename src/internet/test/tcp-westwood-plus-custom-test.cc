// SPDX-License-Identifier: GPL-2.0-only
#include "ns3/tcp-westwood-plus-custom.h"
#include "ns3/tcp-westwood-plus.h"
#include "ns3/tcp-socket-state.h"
#include "ns3/test.h"
#include "ns3/enum.h"
#include "ns3/simulator.h"
#include <limits>
using namespace ns3;
class WestwoodCustomTest : public TestCase {
 uint64_t deliveredBytes{0};
 void Capture(std::string kind,Ptr<const TcpSocketState>,Time,uint64_t bytes,uint64_t,uint64_t){if(kind=="estimate")deliveredBytes=bytes;}
public: WestwoodCustomTest():TestCase("Independent numerical and lifecycle expectations"){}
void DoRun() override {
 auto t=CreateObject<TcpSocketState>();t->m_segmentSize=1000;t->m_minRtt=Seconds(.05);
 auto c=CreateObject<TcpWestwoodPlusCustom>();c->SetAttribute("FilterType",EnumValue(TcpWestwoodPlusCustom::NONE));
 NS_TEST_ASSERT_MSG_EQ(c->TraceConnectWithoutContext("EstimatorEvent",MakeCallback(&WestwoodCustomTest::Capture,this)),true,"estimator trace exists");
 c->PktsAcked(t,100,Seconds(.1));
 NS_TEST_ASSERT_MSG_EQ(c->GetCreditedSegments(),100,"100 segment credits, not 100 ACKs");
 Simulator::Stop(Seconds(.100000001));Simulator::Run();
 NS_TEST_ASSERT_MSG_EQ(c->GetSampleBps(),8000000,"100000 bytes / .1 seconds");
 NS_TEST_ASSERT_MSG_EQ(deliveredBytes,100000,"100 credited segments of MSS 1000 are 100000 bytes");
 NS_TEST_ASSERT_MSG_EQ(c->GetSsThresh(t,1),50000,"BDP in bytes");
 c->PktsAcked(t,1,Seconds(.1));Simulator::Stop(Seconds(.100000001));Simulator::Run();
 NS_TEST_ASSERT_MSG_EQ(c->GetSsThresh(t,1),2000,"two MSS floor");
 Simulator::Destroy();c->Dispose();
 // Tustin zero initialization: first 160 Mb/s -> 8 Mb/s.
 c=CreateObject<TcpWestwoodPlusCustom>();c->PktsAcked(t,2000,Seconds(.1));
 Simulator::Stop(Seconds(.100000001));Simulator::Run();
 NS_TEST_ASSERT_MSG_EQ_TOL(c->GetBandwidthBps(),8000000,1,"zero-history first sample");
 // next raw 8 Mb/s; filtered = .9*8+.05*(160+8)=15.6 Mb/s.
 c->PktsAcked(t,100,Seconds(.1));Simulator::Stop(Seconds(.100000001));Simulator::Run();
 NS_TEST_ASSERT_MSG_EQ_TOL(c->GetBandwidthBps(),15600000,2,"old raw and old filtered remain distinct");
 Simulator::Destroy();c->Dispose();
 // Drive zero-initialized filter to a separately computed known state using NONE,
 // which deliberately retains raw/filtered history when the mode changes.
 c=CreateObject<TcpWestwoodPlusCustom>();c->SetAttribute("FilterType",EnumValue(TcpWestwoodPlusCustom::NONE));
 c->PktsAcked(t,100,Seconds(.1));Simulator::Stop(Seconds(.100000001));Simulator::Run();
 c->SetAttribute("FilterType",EnumValue(TcpWestwoodPlusCustom::TUSTIN));
 c->PktsAcked(t,125,Seconds(.1));Simulator::Stop(Seconds(.100000001));Simulator::Run();
 NS_TEST_ASSERT_MSG_EQ_TOL(c->GetBandwidthBps(),8100000,1,"8,8,10 -> 8.1 Mb/s");
 Simulator::Destroy();c->Dispose();
 c=CreateObject<TcpWestwoodPlusCustom>();c->SetAttribute("FilterType",EnumValue(TcpWestwoodPlusCustom::NONE));
 c->PktsAcked(t,1,Seconds(0));c->PktsAcked(t,1,Seconds(-1));
 NS_TEST_ASSERT_MSG_EQ(c->HasPendingMeasurement(),false,"invalid RTT neither counts nor schedules");
 c->PktsAcked(t,2,Seconds(.1)); // delayed ACK credits
 c->PktsAcked(t,5,Seconds(.2)); // cumulative ACK credits, no reschedule
 c->PktsAcked(t,1,Seconds(.2)); // artificial duplicate ACK credit supplied by socket
 c->PktsAcked(t,0,Seconds(.2)); // incomplete segment before carry reaches MSS
 NS_TEST_ASSERT_MSG_EQ(c->GetCreditedSegments(),8,"segment-credit interface");
 auto fork=DynamicCast<TcpWestwoodPlusCustom>(c->Fork());
 EnumValue<TcpWestwoodPlusCustom::FilterType> forkFilter;fork->GetAttribute("FilterType",forkFilter);
 NS_TEST_ASSERT_MSG_EQ(forkFilter.Get(),TcpWestwoodPlusCustom::NONE,"Fork preserves filter configuration");
 NS_TEST_ASSERT_MSG_EQ(fork->HasPendingMeasurement(),false,"Fork does not inherit event");
 NS_TEST_ASSERT_MSG_EQ(fork->GetBandwidthBps(),0,"Fork starts a fresh connection");
 fork->PktsAcked(t,3,Seconds(.1));
 Simulator::Stop(Seconds(.100000001));Simulator::Run();
 NS_TEST_ASSERT_MSG_EQ(c->GetSampleBps(),640000,"fixed first RTT, not latest RTT");
 NS_TEST_ASSERT_MSG_EQ(fork->GetSampleBps(),240000,"independent simultaneous estimator");
 NS_TEST_ASSERT_MSG_EQ(c->HasPendingMeasurement(),false,"no periodic idle event");
 c->PktsAcked(t,1,Seconds(.1));c->Dispose();
 Simulator::Stop(Seconds(.2));Simulator::Run();
 NS_TEST_ASSERT_MSG_EQ(c->HasPendingMeasurement(),false,"Dispose cancels event");
 Simulator::Destroy();fork->Dispose();
 c=CreateObject<TcpWestwoodPlusCustom>();
 t->m_minRtt=Time::Max();
 NS_TEST_ASSERT_MSG_EQ(c->GetSsThresh(t,100000),2000,"uninitialized RTT and rate safe floor");
 c->SetAttribute("FilterType",EnumValue(TcpWestwoodPlusCustom::NONE));
 c->PktsAcked(t,UINT32_MAX,NanoSeconds(1));Simulator::Stop(NanoSeconds(2));Simulator::Run();
 t->m_minRtt=Seconds(10);
 NS_TEST_ASSERT_MSG_EQ(c->GetSsThresh(t,1),UINT32_MAX,"saturated BDP conversion");
 Simulator::Destroy();c->Dispose();
 // Timer/ACK tie: schedule ACK before scheduling the estimator at the same time.
 c=CreateObject<TcpWestwoodPlusCustom>();c->SetAttribute("FilterType",EnumValue(TcpWestwoodPlusCustom::NONE));
 Simulator::Schedule(Seconds(.1),&TcpWestwoodPlusCustom::PktsAcked,c,t,1,Seconds(.1));
 c->PktsAcked(t,1,Seconds(.1));Simulator::Stop(Seconds(.100000001));Simulator::Run();
 NS_TEST_ASSERT_MSG_EQ(c->GetSampleBps(),160000,"equal-time events follow simulator FIFO UID order");
 Simulator::Destroy();c->Dispose();
 // Reverse insertion order: estimator fires first, ACK starts a new interval.
 c=CreateObject<TcpWestwoodPlusCustom>();c->SetAttribute("FilterType",EnumValue(TcpWestwoodPlusCustom::NONE));
 c->PktsAcked(t,1,Seconds(.1));
 Simulator::Schedule(Seconds(.1),&TcpWestwoodPlusCustom::PktsAcked,c,t,1,Seconds(.1));
 Simulator::Stop(Seconds(.100000001));Simulator::Run();
 NS_TEST_ASSERT_MSG_EQ(c->GetSampleBps(),80000,"timer first excludes tied ACK");
 NS_TEST_ASSERT_MSG_EQ(c->GetCreditedSegments(),1,"tied ACK credited to new window");
 c->CancelMeasurement();c->PktsAcked(t,10,Seconds(.1));
 NS_TEST_ASSERT_MSG_EQ(c->HasPendingMeasurement(),false,"late ACK after application stop ignored");
 Simulator::Destroy();c->Dispose();
 // Sub-millisecond RTT: never round to integer ms.
 c=CreateObject<TcpWestwoodPlusCustom>();c->SetAttribute("FilterType",EnumValue(TcpWestwoodPlusCustom::NONE));
 c->PktsAcked(t,1,MicroSeconds(100));Simulator::Stop(MicroSeconds(101));Simulator::Run();
 NS_TEST_ASSERT_MSG_EQ(c->GetSampleBps(),80000000,"100 us RTT");
 Simulator::Destroy();c->Dispose();
}
};
class WestwoodCustomSuite:public TestSuite {
public: WestwoodCustomSuite():TestSuite("tcp-westwood-plus-custom",Type::UNIT){AddTestCase(new WestwoodCustomTest,TestCase::Duration::QUICK);}
} g_westwoodCustomSuite;
