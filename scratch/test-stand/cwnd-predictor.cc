#include "cwnd-predictor.h"

#include <algorithm>
#include <numeric>
#include <cmath>
#include <limits>

namespace ns3 {

CwndPredictor::CwndPredictor ()
  : m_W      (5000),
    m_p      (4),
    m_alpha  (0.8),
    m_q      (0.97),
    m_trainH (0)
{
  InitQuantilePoints ();
}

void
CwndPredictor::InitQuantilePoints ()
{
  m_qpoints.clear ();

  const double qs[11] =
    {0.05, 0.15, 0.25, 0.35, 0.45,
     0.50, 0.55, 0.65, 0.75, 0.85, 0.95};
  m_qpoints.insert (m_qpoints.end (), qs, qs + 11);
}

void
CwndPredictor::SetWindowSize (std::size_t w)
{
  m_W = (w == 0 ? 1u : w);
}

void
CwndPredictor::SetVarOrder (unsigned p)
{
  m_p = (p == 0 ? 1u : p);
}

void
CwndPredictor::SetExpAlpha (double a)
{
  if (a <= 0.0) a = 0.8;
  if (a >= 1.0) a = 0.999999;
  m_alpha = a;
}

void
CwndPredictor::SetQuantile (double q)
{
  if (q <= 0.0) q = 0.5;
  if (q >= 1.0) q = 0.999999;
  m_q = q;
}

void
CwndPredictor::SetTrainHorizon (std::size_t H)
{
  m_trainH = H;
}

void
CwndPredictor::Reset ()
{
  m_hist.clear ();
}

void
CwndPredictor::Push (const QoSRow& row)
{
  m_hist.push_back (row);
}

bool
CwndPredictor::Ready () const
{
  const std::size_t N        = m_hist.size ();
  const std::size_t minStart = m_W + m_p - 1;

  if (m_trainH == 0)
    {
      return N >= (minStart + 1);
    }
  else
    {
      return N >= (minStart + m_trainH);
    }
}


void
CwndPredictor::BuildTraining (std::vector<std::vector<double>>& X,
                              std::vector<double>&              yR,
                              std::vector<double>&              yB) const
{
  X.clear ();
  yR.clear ();
  yB.clear ();

  const std::size_t N        = m_hist.size ();
  const std::size_t minStart = m_W + m_p - 1;

  if (N <= minStart)
    {
      return;
    }

  std::size_t start = 0;

  if (m_trainH == 0)
    {
      start = minStart;
    }
  else
    {
      std::size_t candidate = N - m_trainH;
      if (candidate < minStart)
        {
          candidate = minStart;
        }
      start = candidate;
    }

  if (start >= N)
    {
      return;
    }

  for (std::size_t i = start; i < N; ++i)
    {
      std::vector<double> feat;
      feat.reserve (1 + 2 * m_p + 2 * m_qpoints.size ());

      feat.push_back (1.0);
      AppendLagFeatures (i, feat);
      AppendWeightedQuantileFeatures (i, feat);

      X.push_back (feat);
      yR.push_back (m_hist[i].rtt_ms);
      yB.push_back (m_hist[i].bw_bpms);
    }
}

void
CwndPredictor::AppendLagFeatures (std::size_t idx,
                                  std::vector<double>& out) const
{
  for (unsigned k = 1; k <= m_p; ++k)
    {
      const std::size_t j = idx - k;
      const QoSRow& row   = m_hist[j];

      out.push_back (row.rtt_ms);
      out.push_back (row.bw_bpms);
    }
}

void
CwndPredictor::AppendWeightedQuantileFeatures (std::size_t upto,
                                               std::vector<double>& out) const
{
  if (m_qpoints.empty () || m_hist.empty ())
    {
      for (std::size_t i = 0; i < m_qpoints.size (); ++i)
        {
          out.push_back (0.0);
          out.push_back (0.0);
        }
      return;
    }

  const std::size_t N = m_hist.size ();
  if (upto > N)
    {
      upto = N;
    }
  if (upto == 0)
    {
      for (std::size_t i = 0; i < m_qpoints.size (); ++i)
        {
          out.push_back (0.0);
          out.push_back (0.0);
        }
      return;
    }

  const std::size_t winSize =
    (upto > m_W ? m_W : upto);
  const std::size_t begin = upto - winSize;

  struct Pair
  {
    double rtt;
    double bw;
  };

  std::vector<Pair> rows (winSize);
  for (std::size_t i = 0; i < winSize; ++i)
    {
      const QoSRow& r = m_hist[begin + i];
      rows[i].rtt = r.rtt_ms;
      rows[i].bw  = r.bw_bpms;
    }

  std::vector<double> w (winSize, 0.0);
  double p = m_alpha;
  if (p <= 0.0 || p >= 1.0)
    {
      p = 0.8;
    }

  const double Wd    = static_cast<double> (winSize);
  double denom = Wd - p * (Wd + 1.0 - std::pow (p, Wd));
  if (std::fabs (denom) < 1e-12)
    {
      const double equi = 1.0 / Wd;
      std::fill (w.begin (), w.end (), equi);
    }
  else
    {
      for (std::size_t j = 0; j < winSize; ++j)
        {
          const double jj = static_cast<double> (j + 1);
          w[j] = (1.0 - p) * (1.0 - std::pow (p, jj)) / denom;
        }
    }

  std::vector<std::size_t> idx (winSize);
  std::iota (idx.begin (), idx.end (), 0);

  std::sort (idx.begin (), idx.end (),
             [&rows](std::size_t a, std::size_t b)
             {
               return rows[a].rtt < rows[b].rtt;
             });

  std::vector<double> cumW (winSize);
  double sumW = 0.0;
  for (std::size_t k = 0; k < winSize; ++k)
    {
      sumW += w[idx[k]];
      cumW[k] = sumW;
    }

  if (sumW <= 0.0)
    {
      const double equi = 1.0 / static_cast<double> (winSize);
      sumW = 1.0;
      for (std::size_t k = 0; k < winSize; ++k)
        {
          cumW[k] = equi * static_cast<double> (k + 1);
        }
    }

  for (double qv : m_qpoints)
    {
      const double target = qv * sumW;
      std::size_t k = 0;
      while (k < winSize && cumW[k] < target)
        {
          ++k;
        }
      if (k >= winSize)
        {
          k = winSize - 1;
        }

      const Pair& sel = rows[idx[k]];
      out.push_back (sel.rtt);
      out.push_back (sel.bw);
    }
}

double
CwndPredictor::EqualWeightQuantileBwTail (std::size_t W,
                                          double q) const
{
  if (m_hist.empty ())
    {
      return 0.0;
    }

  const std::size_t N = m_hist.size ();
  const std::size_t winSize =
    (N > W ? W : N);
  const std::size_t begin = N - winSize;

  std::vector<double> bws;
  bws.reserve (winSize);
  for (std::size_t i = begin; i < N; ++i)
    {
      bws.push_back (m_hist[i].bw_bpms);
    }

  if (bws.empty ())
    {
      return 0.0;
    }

  std::sort (bws.begin (), bws.end ());
  const std::size_t n = bws.size ();

  const double pos = q * static_cast<double> (n - 1);
  const std::size_t lo =
    static_cast<std::size_t> (std::floor (pos));
  const std::size_t hi =
    static_cast<std::size_t> (std::ceil  (pos));
  const double w = pos - static_cast<double> (lo);

  const double loVal = bws[lo];
  const double hiVal = bws[hi];
  return (1.0 - w) * loVal + w * hiVal;
}

bool
CwndPredictor::SolveNormalEquationsTwoTargets (const std::vector<std::vector<double>>& X,
                                               const std::vector<double>&              yR,
                                               const std::vector<double>&              yB,
                                               std::vector<double>&                    betaR,
                                               std::vector<double>&                    betaB) const
{
  const std::size_t m = X.size ();
  if (m == 0) return false;
  const std::size_t F = X[0].size ();
  if (F == 0 || yR.size () != m || yB.size () != m) return false;

  std::vector<std::vector<double>> XtX (F, std::vector<double> (F, 0.0));
  std::vector<double>              XtyR (F, 0.0);
  std::vector<double>              XtyB (F, 0.0);

  for (std::size_t i = 0; i < m; ++i)
    {
      const std::vector<double>& row = X[i];
      const double yiR = yR[i];
      const double yiB = yB[i];
      for (std::size_t a = 0; a < F; ++a)
        {
          const double xa = row[a];
          XtyR[a] += xa * yiR;
          XtyB[a] += xa * yiB;
          for (std::size_t b = a; b < F; ++b)
            {
              XtX[a][b] += xa * row[b];
            }
        }
    }

  for (std::size_t i = 0; i < F; ++i)
    for (std::size_t j = 0; j < i; ++j)
      {
        XtX[i][j] = XtX[j][i];
      }

  std::vector<std::vector<double>> V (F, std::vector<double> (F, 0.0));
  std::vector<double>              lambda (F, 0.0);

  std::vector<std::vector<double>> A = XtX;
  for (std::size_t i = 0; i < F; ++i)
    {
      V[i][i] = 1.0;
    }

  const std::size_t maxIter = F * F * 20 + 20;
  for (std::size_t iter = 0; iter < maxIter; ++iter)
    {
      double maxOff = 0.0;
      std::size_t p = 0, q = 1;
      for (std::size_t i = 0; i < F; ++i)
        {
          for (std::size_t j = i + 1; j < F; ++j)
            {
              const double aij = std::fabs (A[i][j]);
              if (aij > maxOff)
                {
                  maxOff = aij;
                  p = i;
                  q = j;
                }
            }
        }

      double maxDiag = 0.0;
      for (std::size_t i = 0; i < F; ++i)
        {
          maxDiag = std::max (maxDiag, std::fabs (A[i][i]));
        }
      const double eps = 1e-10 * (maxDiag > 1.0 ? maxDiag : 1.0);
      if (maxOff < eps)
        {
          break;
        }

      const double app = A[p][p];
      const double aqq = A[q][q];
      const double apq = A[p][q];

      if (std::fabs (apq) < 1e-20)
        {
          continue;
        }

      double phi = 0.5 * std::atan2 (2.0 * apq, (aqq - app));
      double c   = std::cos (phi);
      double s   = std::sin (phi);

      for (std::size_t k = 0; k < F; ++k)
        {
          if (k != p && k != q)
            {
              double aik = A[p][k];
              double akq = A[q][k];
              A[p][k] = c * aik - s * akq;
              A[k][p] = A[p][k];
              A[q][k] = s * aik + c * akq;
              A[k][q] = A[q][k];
            }
        }

      double appNew = c * c * app - 2.0 * s * c * apq + s * s * aqq;
      double aqqNew = s * s * app + 2.0 * s * c * apq + c * c * aqq;
      A[p][p] = appNew;
      A[q][q] = aqqNew;
      A[p][q] = 0.0;
      A[q][p] = 0.0;

      for (std::size_t k = 0; k < F; ++k)
        {
          double vip = V[k][p];
          double viq = V[k][q];
          V[k][p] = c * vip - s * viq;
          V[k][q] = s * vip + c * viq;
        }
    }

  for (std::size_t i = 0; i < F; ++i)
    {
      lambda[i] = A[i][i];
      if (!std::isfinite (lambda[i]))
        {
          return false;
        }
    }

  double maxLambda = 0.0;
  for (std::size_t i = 0; i < F; ++i)
    {
      if (lambda[i] > maxLambda)
        {
          maxLambda = lambda[i];
        }
    }

  if (maxLambda <= 0.0)
    {
      return false;
    }

  const double lambdaCut = maxLambda * 1e-12;
  std::vector<double> invLambda (F, 0.0);
  for (std::size_t i = 0; i < F; ++i)
    {
      if (lambda[i] > lambdaCut)
        {
          invLambda[i] = 1.0 / lambda[i];
        }
      else
        {
          invLambda[i] = 0.0;
        }
    }

  std::vector<double> tR (F, 0.0);
  std::vector<double> tB (F, 0.0);

  for (std::size_t k = 0; k < F; ++k)
    {
      double accR = 0.0;
      double accB = 0.0;
      for (std::size_t i = 0; i < F; ++i)
        {
          accR += V[i][k] * XtyR[i];
          accB += V[i][k] * XtyB[i];
        }
      tR[k] = accR;
      tB[k] = accB;
    }

  betaR.assign (F, 0.0);
  betaB.assign (F, 0.0);

  for (std::size_t i = 0; i < F; ++i)
    {
      double accR = 0.0;
      double accB = 0.0;
      for (std::size_t k = 0; k < F; ++k)
        {
          const double factor = invLambda[k] * V[i][k];
          accR += factor * tR[k];
          accB += factor * tB[k];
        }
      betaR[i] = accR;
      betaB[i] = accB;
    }

  for (std::size_t i = 0; i < F; ++i)
    {
      if (!std::isfinite (betaR[i]) || !std::isfinite (betaB[i]))
        {
          return false;
        }
    }

  return true;
}

bool
CwndPredictor::PredictNext (double& rtt_pred_ms,
                            double& bw_ref_rb_bpms,
                            double& bw_evar_bpms) const
{
  rtt_pred_ms    = 0.0;
  bw_ref_rb_bpms = 0.0;
  bw_evar_bpms   = 0.0;

  if (m_hist.empty ())
    {
      return false;
    }

  const QoSRow& lastRow = m_hist.back ();

  std::vector<std::vector<double>> X;
  std::vector<double>              yR;
  std::vector<double>              yB;
  BuildTraining (X, yR, yB);

  bw_ref_rb_bpms = EqualWeightQuantileBwTail (m_W, m_q);
  if (!std::isfinite (bw_ref_rb_bpms) || bw_ref_rb_bpms < 0.0)
    {
      bw_ref_rb_bpms = lastRow.bw_bpms;
    }

  if (X.empty ())
    {
      rtt_pred_ms  = lastRow.rtt_ms;
      bw_evar_bpms = lastRow.bw_bpms;
      return false;
    }

  // SVD
  std::vector<double> betaR;
  std::vector<double> betaB;
  bool ok = SolveNormalEquationsTwoTargets (X, yR, yB, betaR, betaB);

  if (!ok)
    {
      rtt_pred_ms  = lastRow.rtt_ms;
      bw_evar_bpms = lastRow.bw_bpms;
      return false;
    }

  const std::size_t F = betaR.size ();
  std::vector<double> feat;
  feat.reserve (F);

  feat.push_back (1.0);
  AppendLagFeatures (m_hist.size (), feat);
  AppendWeightedQuantileFeatures (m_hist.size (), feat);

  while (feat.size () < F)
    {
      feat.push_back (0.0);
    }

  double yhatR = 0.0;
  double yhatB = 0.0;
  for (std::size_t i = 0; i < F; ++i)
    {
      yhatR += feat[i] * betaR[i];
      yhatB += feat[i] * betaB[i];
    }

  if (!std::isfinite (yhatR) || yhatR < 0.0)
    {
      rtt_pred_ms = lastRow.rtt_ms;
    }
  else
    {
      rtt_pred_ms = yhatR;
    }

  if (!std::isfinite (yhatB) || yhatB < 0.0)
    {
      bw_evar_bpms = lastRow.bw_bpms;
    }
  else
    {
      bw_evar_bpms = yhatB;
    }
    
  return true;
}

} // namespace ns3

