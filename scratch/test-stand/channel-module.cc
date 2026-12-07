#include "channel-module.h"
#include "tcp-agent-tag.h"

#include "ns3/traffic-control-module.h"
#include "ns3/point-to-point-net-device.h"
#include "ns3/queue.h"

#include "ns3/traffic-control-layer.h"
#include "ns3/queue-disc.h"

namespace ns3 {

NS_OBJECT_ENSURE_REGISTERED (ChannelModule);

TypeId
ChannelModule::GetTypeId (void)
{
  static TypeId tid = TypeId ("ns3::ChannelModule")
    .SetParent<Object> ()
    .SetGroupName ("Tutorial")
    .AddConstructor<ChannelModule> ();
  return tid;
}

ChannelModule::ChannelModule () {}
ChannelModule::~ChannelModule () {}

void
ChannelModule::Configure (DataRate dataRate, Time delay)
{
  m_dataRate = dataRate;
  m_delay    = delay;
}

void
ChannelModule::Install (Ptr<Node> n0, Ptr<Node> n1,
                        NetDeviceContainer &devices,
                        Ipv4InterfaceContainer &ifaces)
{
  PointToPointHelper p2p;
  p2p.SetDeviceAttribute ("DataRate", DataRateValue (m_dataRate));
  p2p.SetDeviceAttribute ("Mtu",      UintegerValue (1500));
  p2p.SetChannelAttribute ("Delay",   TimeValue (m_delay));

  devices = p2p.Install (n0, n1);

  Ptr<PointToPointNetDevice> dev0 =
    DynamicCast<PointToPointNetDevice> (devices.Get (0));
  if (dev0 && dev0->GetQueue ())
    {
      NS_ABORT_MSG_IF(!dev0->GetQueue ()->TraceConnectWithoutContext(
        "Dequeue", MakeCallback (&ChannelModule::OnDequeue, this)), "Missing channel trace");
      
      NS_ABORT_MSG_IF(!dev0->GetQueue ()->TraceConnectWithoutContext(
        "Drop", MakeCallback (&ChannelModule::OnDrop, this)), "Missing channel trace");
    }

  Ptr<PointToPointNetDevice> dev1 =
    DynamicCast<PointToPointNetDevice> (devices.Get (1));
  if (dev1 && dev1->GetQueue ())
    {
      NS_ABORT_MSG_IF(!dev1->GetQueue ()->TraceConnectWithoutContext(
        "Dequeue", MakeCallback (&ChannelModule::OnDequeue, this)), "Missing channel trace");

      NS_ABORT_MSG_IF(!dev1->GetQueue ()->TraceConnectWithoutContext(
        "Drop", MakeCallback (&ChannelModule::OnDrop, this)), "Missing channel trace");
    }
  
  
  Ipv4AddressHelper ipv4;
  ipv4.SetBase ("10.1.1.0", "255.255.255.0");
  ifaces = ipv4.Assign (devices);
}

void
ChannelModule::AttachQueueDiscDropTraces (Ptr<Node> n0, Ptr<Node> n1,
                                         const NetDeviceContainer &devices)
{
  // n0/dev0
  Ptr<TrafficControlLayer> tcl0 = n0->GetObject<TrafficControlLayer> ();
  if (tcl0)
    {
      Ptr<NetDevice> nd0 = devices.Get (0);
      Ptr<QueueDisc> qd0 = tcl0->GetRootQueueDiscOnDevice (nd0);
      if (qd0)
        {
          NS_ABORT_MSG_IF(!qd0->TraceConnectWithoutContext(
            "Drop", MakeCallback (&ChannelModule::OnQueueDiscDrop, this)), "Missing channel trace");
        }
    }

  // n1/dev1
  Ptr<TrafficControlLayer> tcl1 = n1->GetObject<TrafficControlLayer> ();
  if (tcl1)
    {
      Ptr<NetDevice> nd1 = devices.Get (1);
      Ptr<QueueDisc> qd1 = tcl1->GetRootQueueDiscOnDevice (nd1);
      if (qd1)
        {
          NS_ABORT_MSG_IF(!qd1->TraceConnectWithoutContext(
            "Drop", MakeCallback (&ChannelModule::OnQueueDiscDrop, this)), "Missing channel trace");
        }
    }
}



void
ChannelModule::OnDrop (Ptr<const Packet> p)
{
  if (!p) return;

  m_bytesDropInBucket += p->GetSize ();

  TcpAgentTag tag;
  if (p->PeekPacketTag (tag))
    {
      m_bytesTcpAgentDropInBucket += p->GetSize ();
    }
}

void
ChannelModule::OnQueueDiscDrop (Ptr<const QueueDiscItem> item)
{
  if (!item) return;

  Ptr<const Packet> p = item->GetPacket ();
  if (!p) return;

  // 这里你可以选择：也统计总体 drop，或者只统计 agent drop
  m_bytesDropInBucket += p->GetSize ();

  TcpAgentTag tag;
  if (p->PeekPacketTag (tag))
    {
      m_bytesTcpAgentDropInBucket += p->GetSize ();
    }
}



void
ChannelModule::OnDequeue (Ptr<const Packet> p)
{
  if (!p) return;

  m_bytesDeqInBucket += p->GetSize ();

  TcpAgentTag tag;
  if (p->PeekPacketTag (tag))
    {
      m_bytesTcpAgentInBucket += p->GetSize ();
    }
}

double
ChannelModule::GetCapacityBpms () const
{
  return static_cast<double> (m_dataRate.GetBitRate ()) / 8.0 / 1000.0;
}

double
ChannelModule::EndBucketAndGetUsageBpms (double tickMs)
{
  double used         = 0.0;
  double usedTcpAgent = 0.0;

  if (tickMs > 0.0)
    {
      used         = static_cast<double> (m_bytesDeqInBucket)      / tickMs;
      usedTcpAgent = static_cast<double> (m_bytesTcpAgentInBucket) / tickMs;
    }

  m_lastTcpAgentBpms = usedTcpAgent;
  
  const double denom =
    static_cast<double> (m_bytesTcpAgentInBucket + m_bytesTcpAgentDropInBucket);
  if (denom > 0.0)
    {
      m_lastTcpAgentLossRate =
        static_cast<double> (m_bytesTcpAgentDropInBucket) / denom;
    }
  else
    {
      m_lastTcpAgentLossRate = 0.0;
    }

  m_bytesDeqInBucket      = 0;
  m_bytesTcpAgentInBucket = 0;
  
  m_bytesDropInBucket          = 0;
  m_bytesTcpAgentDropInBucket  = 0;
  

  return used;
}

double
ChannelModule::GetTcpAgentUsageBpms () const
{
  return m_lastTcpAgentBpms;
}

double
ChannelModule::GetTcpAgentLossRate () const
{
  return m_lastTcpAgentLossRate;
}

} // namespace ns3
