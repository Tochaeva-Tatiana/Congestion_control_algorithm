#ifndef NOISE_APP_H
#define NOISE_APP_H

#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/applications-module.h"

#include <string>
#include <vector>
#include <fstream>

namespace ns3 {

class NoiseApp : public Application
{
public:
  static TypeId GetTypeId (void);
  NoiseApp ();
  virtual ~NoiseApp ();

  void SetPeers (Ptr<Node> client, Ptr<Node> server, Ipv4Address serverAddr);

private:

  void StartApplication () override;
  void StopApplication () override;

  void EnsureUdpSink (uint16_t port);

  ApplicationContainer MakeOnOff (std::string rateStr, uint16_t dstPort,
                                  std::string onTime, std::string offTime,
                                  Time start, Time stop);
  void SetupDynamicPoissonNoise (uint16_t port, double lambda,
                                 uint32_t listSize, double maxRateMbps);
                                
  // Scenario D logging
  void EnsureNoiseLogOpen ();
  void WriteNoiseHeaderIfNeeded ();
  void LogNoiseTick ();
  void SetNoiseRate (Ptr<Application> appPtr, int rateMbps);



private:

  std::string m_scenario;
  uint32_t    m_udpPacketSize;
  uint16_t    m_udpPortBase;

  double      m_A_rateMbps;

  double      m_B_rateMbps;
  double      m_B_startSec;

  double      m_C_rate1Mbps;
  double      m_C_rate2Mbps;
  double      m_C_periodSec;
  
  // Scenario D (Poisson)
  double      m_D_ratePerc;
  double      m_D_intervalSec;
  std::string m_linkRate;
  uint32_t    m_D_randomSeed;
  double      m_simDurationSec;  

  // Scenario D logging
  std::string   m_noiseCsvName;
  double        m_noiseLogIntervalMs;
  std::ofstream m_noiseOs;
  bool          m_noiseHeaderWritten;
  EventId       m_noiseLogEvent;
  double        m_currentNoiseMbps;

  Ptr<Node>     m_client;
  Ptr<Node>     m_server;
  Ipv4Address   m_serverAddr;

  std::vector<ApplicationContainer> m_apps;
};

} // namespace ns3 增加泊松分布的噪声流，作为竞争流

#endif // NOISE_APP_H

