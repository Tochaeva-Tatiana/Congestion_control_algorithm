#include "poisson-generator.h"
#include <cmath>
#include <fstream>
#include <iostream>

// 构造函数
PoissonGenerator::PoissonGenerator(uint32_t seed, double lambda, uint32_t listLength, double maxValue)
    : m_seed(seed), m_currentSeed(seed), m_lambda(lambda), m_listLength(listLength), m_maxValue(maxValue) {
    GenerateList();
}

// 获取指定位置的随机数
int PoissonGenerator::GetValue(size_t index) const {
    if (index < m_randomList.size()) {
        return m_randomList[index];
    }
    return 0;
}

// 获取整个列表
const std::vector<int>& PoissonGenerator::GetList() const {
    return m_randomList;
}

// 保存列表到CSV文件
void PoissonGenerator::SaveToCSV(const std::string& filename) const {
    std::ofstream file(filename);
    if (!file.is_open()) {
        std::cerr << "无法打开文件: " << filename << std::endl;
        return;
    }
    
    file << "Index, NoiseRate" << std::endl;
    for (size_t i = 0; i < m_randomList.size(); ++i) {
        file << i << "," << m_randomList[i] << std::endl;
    }
    file.close();
}

// 线性同余生成器 (LCG)
uint32_t PoissonGenerator::LCG() {
    // LCG参数: a = 1664525, c = 1013904223, m = 2^32
    m_currentSeed = (1664525 * m_currentSeed + 1013904223) % 4294967296UL;
    return m_currentSeed;
}

// 生成[0,1)范围内的均匀分布随机数
double PoissonGenerator::Uniform() {
    return static_cast<double>(LCG()) / 4294967296.0;
}

// Knuth的泊松分布生成算法
int PoissonGenerator::GeneratePoisson() {
    double L = std::exp(-m_lambda);
    double p = 1.0;
    int k = 0;
    
    do {
        k++;
        p *= Uniform();
    } while (p > L);
    
    return k - 1;
}
int PoissonGenerator::MiddleGeneratePoisson(){
    double logL = -m_lambda;  // ln(exp(-λ)) = -λ
    double logP = 0.0;        // ln(p)
    int k = 0;
    
    do {
        k++;
        // 使用对数加法：ln(p * u) = ln(p) + ln(u)
        logP += std::log(Uniform());
    } while (logP > logL);
    
    return k - 1;
}
// 生成泊松分布的随机数列表
void PoissonGenerator::GenerateList() {
    m_randomList.clear();
    m_randomList.reserve(m_listLength);
    
    // 重置种子以确保可重复性
    m_currentSeed = m_seed;
    
    for (uint32_t i = 0; i < m_listLength; ++i) {
        int poissonValue;
        if(m_lambda < 30) 
            poissonValue = GeneratePoisson();
        else
            poissonValue = MiddleGeneratePoisson();
        // 限制在0-100范围内
        if (poissonValue > m_maxValue) {
            poissonValue = m_maxValue;
        }
        m_randomList.push_back(poissonValue);
    }
}