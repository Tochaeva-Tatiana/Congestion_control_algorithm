#ifndef CWND_PREDICTOR_H
#define CWND_PREDICTOR_H

#include <cstdint>
#include <cstddef>
#include <vector>

namespace ns3 {

struct QoSRow
{
  uint64_t t_ms;
  double   rtt_ms;
  double   bw_bpms;
};

class CwndPredictor
{
public:
  CwndPredictor();
  ~CwndPredictor() = default;

  void SetWindowSize    (std::size_t w);
  void SetVarOrder      (unsigned    p);
  void SetExpAlpha      (double      a);
  void SetQuantile      (double      q);
  void SetTrainHorizon  (std::size_t H);

  void Reset();
  void Push (const QoSRow& row);
  bool Ready() const;

  bool PredictNext (double& rtt_pred_ms,
                    double& bw_ref_rb_bpms,
                    double& bw_evar_bpms) const;

private:
  void BuildTraining (std::vector<std::vector<double>>& X,
                      std::vector<double>&              yR,
                      std::vector<double>&              yB) const;

  void AppendLagFeatures (std::size_t idx,
                          std::vector<double>& out) const;

  void AppendWeightedQuantileFeatures (std::size_t upto,
                                       std::vector<double>& out) const;

  double EqualWeightQuantileBwTail (std::size_t W,
                                    double q) const;

  bool SolveNormalEquationsTwoTargets (const std::vector<std::vector<double>>& X,
                                       const std::vector<double>&              yR,
                                       const std::vector<double>&              yB,
                                       std::vector<double>&                    betaR,
                                       std::vector<double>&                    betaB) const;

  void InitQuantilePoints ();

private:
  std::size_t          m_W;
  unsigned             m_p;
  double               m_alpha;
  double               m_q;
  std::size_t          m_trainH;

  std::vector<double>  m_qpoints;
  std::vector<QoSRow>  m_hist;
};

} // namespace ns3

#endif // CWND_PREDICTOR_H
