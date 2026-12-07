#ifndef CHANNEL_MODULE_H
#define CHANNEL_MODULE_H

#include "ns3/core-module.h"
#include <fstream>
#include "ns3/point-to-point-module.h"
#include "ns3/internet-module.h"
#include "ns3/packet.h"
#include "ns3/queue-disc.h"

namespace ns3 {

class ChannelModule : public Object
{
public:
  static TypeId GetTypeId (void);
  ChannelModule ();
  virtual ~ChannelModule ();

  void Configure (DataRate dataRate, Time delay);

  void Install (Ptr<Node> n0, Ptr<Node> n1,
                NetDeviceContainer &devices,
                Ipv4InterfaceContainer &ifaces);

  void AttachQueueDiscDropTraces (Ptr<Node> n0, Ptr<Node> n1,
                                  const NetDeviceContainer &devices);
  
  double GetCapacityBpms () const;

  double EndBucketAndGetUsageBpms (double tickMs);

  double GetTcpAgentUsageBpms () const;
  
  double GetTcpAgentLossRate () const;

private:

  void OnDequeue (Ptr<const Packet> p);
  void OnDrop (Ptr<const Packet> p);
  
  void OnQueueDiscDrop (Ptr<const QueueDiscItem> item);
  

private:
  DataRate m_dataRate { DataRate ("200Mbps") };
  Time     m_delay    { MilliSeconds (10)   };

  uint64_t m_bytesDeqInBucket      { 0 };
    
  uint64_t m_bytesTcpAgentInBucket { 0 };
  
  uint64_t m_bytesDropInBucket         { 0 };
  uint64_t m_bytesTcpAgentDropInBucket { 0 };

  double   m_lastTcpAgentBpms      { 0.0 };
  
  double   m_lastTcpAgentLossRate  { 0.0 };
};

} // namespace ns3

#endif // CHANNEL_MODULE_H

