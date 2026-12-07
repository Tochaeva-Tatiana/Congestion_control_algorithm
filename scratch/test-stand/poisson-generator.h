#ifndef POISSON_GENERATOR_H
#define POISSON_GENERATOR_H

#include <vector>
#include <cstdint>
#include <string>

class PoissonGenerator {
public:
    // 构造函数
    PoissonGenerator(uint32_t seed, double lambda, uint32_t listLength,  double maxValue);
    
    // 获取指定位置的随机数
    int GetValue(std::size_t index) const;
    
    // 获取整个列表
    const std::vector<int>& GetList() const;
    
    // 保存列表到CSV文件
    void SaveToCSV(const std::string& filename) const;
    
private:
    // 线性同余生成器 (LCG) - 返回无符号整数
    uint32_t LCG();
    
    // 生成[0,1)范围内的均匀分布随机数
    double Uniform();
    
    // Knuth的泊松分布生成算法
    int GeneratePoisson();
    
    //使用对数加法泊松分布生成
    int MiddleGeneratePoisson();

    // 生成泊松分布的随机数列表
    void GenerateList();
    
    uint32_t m_seed;        // 随机数种子
    uint32_t m_currentSeed; // 当前种子状态
    double m_lambda;        // 泊松分布参数λ
    uint32_t m_listLength;       // 列表长度
    std::vector<int> m_randomList; // 随机数列表
    double m_maxValue;
};

#endif // POISSON_GENERATOR_H