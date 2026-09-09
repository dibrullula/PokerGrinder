#pragma once
#include "scoreBoardGenerator.hpp"
#include "stats.hpp"
using u64 = uint64_t;
inline bool isOverlap(u64 hand1, u64 hand2) {
    return (hand1 & hand2) != 0;
}
enum class strategies {Check, XSraise, SRaise, LRaise, XLRaise}; 
inline double StrategyFactor(strategies s) {
    switch(s) {
        case strategies::Check:
            return 1.0; 
        case strategies::XSraise:
            return 1.1; 
        case strategies::SRaise:
            return 1.5; 
        case strategies::LRaise:
            return 2.0; 
        case strategies::XLRaise:
            return 3.0; 
    }
}
class Engine {
    public:
        u64 board; 
        u64 myHand; 
        double pot; 
        int runCount; 
        std::array<Equity, HandTable::COUNT> precomputedEquity;
        std::array<double, HandTable::COUNT> range;
        int numPlayersActive; 
        Engine(u64 board, u64 myHand, const StratScoreBoard &scoreBoard, int NPlayers, std::array<double, HandTable::COUNT> &range, double pot = 0.0, int numPlayersActive) {
            this->board = board; 
            this->myHand = myHand; 
            this->range = range;
            this->pot = pot;
            this->numPlayersActive = numPlayersActive;
            //precompute equity for all possible opponent
            for(int i = 0; i < HandTable::COUNT; i++) {
                if(!isOverlap(myHand | board, HandTable::mask(i))) {
                    precomputedEquity[i] = naiveEquity(scoreBoard, myHand, NPlayers, range);
                } else {
                    precomputedEquity[i] = Equity{0.0, 0.0, 0.0};
                }
            }
            runCount = std::popcount(board);
        }; 
        double singleStrategyEquity(std::vector<strategies> strategy) {
            double equity = 0.0; 
            //monteCarlo simulation: every other player calls if it's convenient for them. 
        }
        std::vector <double> strategyEquity(){
            std::vector<std::vector<strategies>> possibleStrategies;
            switch(runCount) {
                case 3: 
                    possibleStrategies = {{strategies::Check, strategies::XSraise}, {strategies::Check, strategies::SRaise}, {strategies::Check, strategies::LRaise}, {strategies::Check, strategies::XLRaise}};
                    break;
                case 4:
                    for(int i = 0; i < 4; i++) {
                        for(int j = 0; j < 4; j++) {
                            possibleStrategies.push_back({static_cast<strategies>(i), static_cast<strategies>(j)});
                        }
                    }
                    break;
                case 5:
                    for(int i = 0; i < 4; i++) {
                        for(int j = 0; j < 4; j++) {            
                            for(int k = 0; k < 4; k++) {
                                possibleStrategies.push_back({static_cast<strategies>(i), static_cast<strategies>(j), static_cast<strategies>(k)});
                            }
                        }       
            }
        };
        std::vector<double> strategyEquityResults;
        for(auto &strategy : possibleStrategies) {
            //compute equity for each strategy
            strategyEquityResults.push_back(singleStrategyEquity(strategy));
        }
        

    }
};