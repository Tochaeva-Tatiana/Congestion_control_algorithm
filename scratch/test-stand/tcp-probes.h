// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "ns3/core-module.h"
#include "ns3/internet-module.h"
#include "ns3/applications-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/ppp-header.h"
#include <fstream>
#include <iomanip>
#include "ns3/traffic-control-module.h"
namespace ns3 {
/** Deterministic receiver-side loss, recorded independently of TCP traces. */
class ProbeLoss : public ErrorModel {
public:
 static TypeId GetTypeId(){static TypeId t=TypeId("ns3::WestwoodProbeLoss").SetParent<ErrorModel>().AddConstructor<ProbeLoss>();return t;}
 std::string mode;
 bool fired=false;
 uint32_t seen=0;
 std::ofstream f{"injected-loss.csv"};
 ProbeLoss(){f<<"time_s,sequence,payload_bytes,mode\n";}
 bool DoCorrupt(Ptr<Packet> packet) override {
  auto p=packet->Copy();PppHeader ppp;p->RemoveHeader(ppp);
  if(ppp.GetProtocol()!=0x0021)return false;
  Ipv4Header ip;p->RemoveHeader(ip);if(ip.GetProtocol()!=6)return false;
  TcpHeader tcp;p->RemoveHeader(tcp);if(!p->GetSize())return false;
  double now=Simulator::Now().GetSeconds();
  bool drop=(mode=="fast-loss"&&!fired&&now>=0.7)||(mode=="rto"&&now>=1.0&&now<2.5);
  if(mode=="partial-loss"&&now>=0.7){++seen;drop=seen==1||seen==5;}
  if(drop){fired=true;f<<std::setprecision(17)<<now<<','<<tcp.GetSequenceNumber().GetValue()<<','<<p->GetSize()<<','<<mode<<'\n';}
  return drop;
 }
 void DoReset()override{fired=false;}
};
inline void InstallTcpProbe(const std::string& mode,NodeContainer nodes,NetDeviceContainer devices,Ipv4InterfaceContainer ifs,double dur){
 if(mode=="fast-loss"||mode=="partial-loss"||mode=="rto"){
  auto e=CreateObject<ProbeLoss>();e->mode=mode;
  devices.Get(1)->SetAttribute("ReceiveErrorModel",PointerValue(e));
 }
 if(mode=="ack-compression"){
  // Reverse UDP bursts queue ACKs in the same physical path, then release at
  // 100 Mbps while the target forward path runs at 10 Mbps. No ACK fabrication.
  DynamicCast<PointToPointNetDevice>(devices.Get(1))->SetAttribute("DataRate",DataRateValue(DataRate("100Mbps")));
  TrafficControlHelper tch;tch.Uninstall(devices.Get(1));tch.SetRootQueueDisc("ns3::FifoQueueDisc","MaxSize",QueueSizeValue(QueueSize("1000p")));tch.Install(devices.Get(1));
  PacketSinkHelper sink("ns3::UdpSocketFactory",InetSocketAddress(Ipv4Address::GetAny(),9000));auto sk=sink.Install(nodes.Get(0));sk.Start(Seconds(0));
  OnOffHelper burst("ns3::UdpSocketFactory",InetSocketAddress(ifs.GetAddress(0),9000));
  burst.SetAttribute("DataRate",DataRateValue(DataRate("110Mbps")));burst.SetAttribute("PacketSize",UintegerValue(1000));
  burst.SetAttribute("OnTime",StringValue("ns3::ConstantRandomVariable[Constant=0.05]"));
  burst.SetAttribute("OffTime",StringValue("ns3::ConstantRandomVariable[Constant=0.05]"));
  auto apps=burst.Install(nodes.Get(1));apps.Start(Seconds(.8));apps.Stop(Seconds(dur));
 }
}
}
