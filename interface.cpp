#include<iostream>
#include"handParser.hpp"
#include"Card.hpp"
#include"stats.hpp"
#include"scoreBoardGenerator.hpp"
#include<vector>
#include<iomanip>

const std::array<double, HandTable::COUNT> defaultRange = []{
    std::array<double, HandTable::COUNT> r{};
    for(int i = 0; i < HandTable::COUNT; i++) {
        r[i] = 1.0 / HandTable::COUNT;
    }
    return r;
}();
void printPercentage(double p) {
    std::cout << std::fixed << std::setprecision(2) << p * 100.0 << "%";
}
enum class BoardState {Flop, Turn, River};
void printEquity(const Equity &e, BoardState state) {
    if(state == BoardState::Flop) std::cout << "Flop equity: " << std::endl; 
    else if(state == BoardState::Turn) std::cout << "Turn equity: " << std::endl; 
    else if(state == BoardState::River) std::cout << "River equity: " << std::endl;
    std::cout << "W probability: ";
    printPercentage(e.win); std::cout<<std::endl; 
    std::cout << "T probability: "; 
    printPercentage(e.tie); std::cout << std::endl; 
    std::cout << "L probability: "; printPercentage(e.lose); std::cout << std::endl;
}
//handles Stats output
bool outputStats(std::vector<Card> myHand, std::vector<Card> boardCards, int NPlayers, const std::array<double, HandTable::COUNT> &range){
    //set up the scoreBoard
    StratScoreBoard sb(boardCards);
    stratEquity e = stratifiedMonteCarlo(sb, HandTable::index(myHand[0], myHand[1]), NPlayers, 1000000, 12345);
    switch(boardCards.size()){
        case 3: 
            printEquity(e.flopEq, BoardState::Flop);
            printEquity(e.turnEq, BoardState::Turn);
            printEquity(e.riverEq, BoardState::River);
            break; 
        case 4: 
            printEquity(e.turnEq, BoardState::Turn);
            printEquity(e.riverEq, BoardState::River);
            break; 
        case 5: 
            printEquity(e.riverEq, BoardState::River);
            break; 
    }
    if(boardCards.size() == 5) return false;
    return true;
}


int main(){
    int NPlayers;
    std::cout << "enter number of players: " << std::flush;
    std::cin >> NPlayers;
    std::cin.ignore();
    std::cout << "\n"; 
    std::vector<Card> boardCards, myHandCards;
    while(true){
        std::cout << "...new hand is being initialized..." << std::endl;
        std::string hand, board; 
        //hand detecting 
        
        while(true){
            std::cout << "enter your hand (e.g. AsKd): " << std::endl;
        std::getline(std::cin, hand);
            try{
                myHandCards = parseHand(hand); 
                break; 
            } catch(const InvalidHandError &e){
                std::cout << "error: " << e.what() << std::endl;
            }
        }
        
        while(true){
            std::cout << "enter the board (e.g. 3h4d5c): " << std::endl;
            std::getline(std::cin, board);
            try{
                boardCards = parseBoard(board);   
                break;
            } catch(const InvalidHandError &e){
                std::cout << "error: " << e.what() << std::endl;     
            }
            
        }

        bool continueOutput = outputStats(myHandCards, boardCards, NPlayers, defaultRange);
        while(continueOutput){
            //here I would like to cancel preceding lines so that equity prints more cleanly, but I don't know how to do that in a cross-platform way.
            while(true){
                std::string nextCard;
                std::cout << "enter the next card (e.g. 6h): " << std::endl;
                std::getline(std::cin, nextCard);
                try{
                    Card c = parseCard(nextCard);
                    boardCards.push_back(c);
                    continueOutput = outputStats(myHandCards, boardCards, NPlayers, defaultRange);
                    if (!continueOutput) break;
                } catch(const InvalidHandError &e){
                    std::cout << "error: " << e.what() << std::endl;
                }
            }
        }
        std::cout << std::endl << "hand is over, press enter to continue or type \"quit\" to exit" << std::endl;
        std::string quit; 
        std::getline(std::cin, quit);
        if(quit == "quit") break; 
        else{
            boardCards.clear();
            myHandCards.clear();
        }



    }
    return 0; 
}


