#ifndef TCP_AGENT_TAG_H
#define TCP_AGENT_TAG_H

#include "ns3/tag.h"
#include "ns3/type-id.h"

namespace ns3 {

class TcpAgentTag : public Tag
{
public:
  TcpAgentTag () {}

  static TypeId GetTypeId (void)
  {
    static TypeId tid = TypeId ("ns3::TcpAgentTag")
      .SetParent<Tag> ()
      .SetGroupName ("Tutorial");
    return tid;
  }

  virtual TypeId GetInstanceTypeId () const override
  {
    return GetTypeId ();
  }

  virtual uint32_t GetSerializedSize () const override { return 0; }
  virtual void Serialize (TagBuffer) const override {}
  virtual void Deserialize (TagBuffer) override {}
  virtual void Print (std::ostream &os) const override { os << "TcpAgentTag"; }
};

} // namespace ns3

#endif // TCP_AGENT_TAG_H

