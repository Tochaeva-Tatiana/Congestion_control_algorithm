#ifndef TCP_SINK_APP_H
#define TCP_SINK_APP_H

#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/applications-module.h"

namespace ns3 {

class TcpSinkApp
{
public:
  TcpSinkApp();
  ~TcpSinkApp();

  void Install (Ptr<Node> node,
                Address   listenAddress,
                uint16_t  port);
  Ptr<Application> GetApplication();

  Ptr<PacketSink> GetSink();

private:
  Ptr<PacketSink> m_sinkApp;
};

} // namespace ns3

#endif // TCP_SINK_APP_H

