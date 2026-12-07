#include "tcp-sink-app.h"

namespace ns3 {

TcpSinkApp::TcpSinkApp ()
  : m_sinkApp (nullptr)
{
}

TcpSinkApp::~TcpSinkApp () {}

void
TcpSinkApp::Install (Ptr<Node> node,
                     Address   listenAddress,
                     uint16_t  port)
{
  PacketSinkHelper sinkHelper ("ns3::TcpSocketFactory",
                               InetSocketAddress (Ipv4Address::GetAny (), port));
  ApplicationContainer apps = sinkHelper.Install (node);
  m_sinkApp = DynamicCast<PacketSink> (apps.Get (0));
  apps.Start (Seconds (0.0));
}

Ptr<Application>
TcpSinkApp::GetApplication ()
{
  return m_sinkApp;
}

Ptr<PacketSink>
TcpSinkApp::GetSink ()
{
  return m_sinkApp;
}

} // namespace ns3

