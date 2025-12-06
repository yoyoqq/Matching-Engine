#include "main.hpp"
#include <bits/stdc++.h>
using namespace std;

struct Order {
    int id;
    string symbol;
    bool isBuy;
    double price;
    string priceStr;
    int volume;
    long long timestamp;
};

struct Book {
    map<double, deque<int>, greater<double>> bids; // high to low
    map<double, deque<int>, less<double>>    asks;  // low to high
};

long long g_time = 0;
vector<string> output;
unordered_map<string, Book> books;
unordered_map<int, Order> orders;

// split string by commas 
vector<string> split(string& s) {
    vector<string> res;
    string cur;
    for (char c : s) {
        if (c == ',') { 
            res.push_back(cur); 
            cur.clear(); 
        } else {
            cur.push_back(c);
        }
    }
    res.push_back(cur);
    return res;
}

void remove_order_from_book(Book& book, Order& order) {
    if (order.isBuy) {
        auto it = book.bids.find(order.price);
        if (it != book.bids.end()) {
            auto& dq = it->second;   // deque of order ids at this price level
            for (auto dit = dq.begin(); dit != dq.end(); ++dit) {
                if (*dit == order.id) {
                    dq.erase(dit);
                    break;
                }
            }
            if (dq.empty()) {
                book.bids.erase(it);
            }
        }
    } else {
        auto it = book.asks.find(order.price);
        if (it != book.asks.end()) {
            auto& dq = it->second;
            for (auto dit = dq.begin(); dit != dq.end(); ++dit) {
                if (*dit == order.id) {
                    dq.erase(dit);
                    break;
                }
            }
            if (dq.empty()) {
                book.asks.erase(it);
            }
        }
    }
}

// add order depending on side
void add_order_to_book(Book& book, Order& order) {
    if (order.isBuy) {
        book.bids[order.price].push_back(order.id);
    } else {
        book.asks[order.price].push_back(order.id);
    }
}

void emit_trade(string& symbol, string& priceStr, int volume, int aggressor_id, int passive_id) {
    ostringstream oss;
    oss << symbol << "," << priceStr << "," << volume << "," << aggressor_id << "," << passive_id;
    output.push_back(oss.str());
}

void match_order(Order& aggressor) {
    Book& book = books[aggressor.symbol];
    
    while (aggressor.volume > 0) {
        if (aggressor.isBuy) {
            // Buy order matches with sell orders (asks)
            if (book.asks.empty()) break;
            
            double best_ask = book.asks.begin()->first;
            if (best_ask > aggressor.price) break; // Can't match
            
            auto& dq = book.asks.begin()->second;
            int passive_id = dq.front();
            Order& passive = orders[passive_id];
            
            int trade_volume = min(aggressor.volume, passive.volume);
            
            // Trade price is passive order's price
            emit_trade(aggressor.symbol, passive.priceStr, trade_volume, 
                      aggressor.id, passive.id);
            
            aggressor.volume -= trade_volume;
            passive.volume -= trade_volume;
            
            if (passive.volume == 0) {
                dq.pop_front();
                if (dq.empty()) {
                    book.asks.erase(book.asks.begin());
                }
                orders.erase(passive.id);
            }
        } else {
            // Sell order matches with buy orders (bids)
            if (book.bids.empty()) break;
            
            double best_bid = book.bids.begin()->first;
            if (best_bid < aggressor.price) break; // Can't match
            
            auto& dq = book.bids.begin()->second;
            int passive_id = dq.front();
            Order& passive = orders[passive_id];
            
            int trade_volume = min(aggressor.volume, passive.volume);
            
            // Trade price is passive order's price
            emit_trade(aggressor.symbol, passive.priceStr, trade_volume, 
                      aggressor.id, passive.id);
            
            aggressor.volume -= trade_volume;
            passive.volume -= trade_volume;
            
            if (passive.volume == 0) {
                dq.pop_front();
                if (dq.empty()) {
                    book.bids.erase(book.bids.begin());
                }
                orders.erase(passive.id);
            }
        }
    }
}

// insert into book 
void handle_insert(vector<string>& cmd) {
    int id = stoi(cmd[1]);
    string symbol = cmd[2];
    bool is_buy = (cmd[3] == "BUY");
    string price_str = cmd[4];
    double price = stod(price_str);
    int volume = stoi(cmd[5]);
    
    Order order{id, symbol, is_buy, price, price_str, volume, g_time++};
    orders[id] = order;
    
    // Try to match
    match_order(orders[id]);
    
    // Add remaining volume to book
    if (orders[id].volume > 0) {
        add_order_to_book(books[symbol], orders[id]);
    } else {
        orders.erase(id);
    }
}

void handle_pull(vector<string>& cmd) {
    int id = stoi(cmd[1]);
    
    auto it = orders.find(id);
    if (it == orders.end()) return;
    
    Order& order = it->second;
    Book& book = books[order.symbol];
    
    remove_order_from_book(book, order);
    orders.erase(it);
}

void handle_amend(vector<string>& cmd) {
    int id = stoi(cmd[1]);
    string new_price_str = cmd[2];
    double new_price = stod(new_price_str);
    int new_volume = stoi(cmd[3]);
    
    auto it = orders.find(id);
    if (it == orders.end()) return;
    
    Order old_order = it->second;
    Book& book = books[old_order.symbol];
    
    bool price_changed = (fabs(new_price - old_order.price) > 1e-9);
    bool volume_decreased_only = !price_changed && (new_volume < old_order.volume);
    
    // Find current position in queue before removing (for volume decrease only case)
    int queue_position = -1;
    if (volume_decreased_only) {
        if (old_order.isBuy) {
            auto map_it = book.bids.find(old_order.price);
            if (map_it != book.bids.end()) {
                auto& dq = map_it->second;
                for (size_t i = 0; i < dq.size(); i++) {
                    if (dq[i] == id) {
                        queue_position = i;
                        break;
                    }
                }
            }
        } else {
            auto map_it = book.asks.find(old_order.price);
            if (map_it != book.asks.end()) {
                auto& dq = map_it->second;
                for (size_t i = 0; i < dq.size(); i++) {
                    if (dq[i] == id) {
                        queue_position = i;
                        break;
                    }
                }
            }
        }
    }
    
    // Remove from current position
    remove_order_from_book(book, old_order);
    
    // Update order
    orders[id].price = new_price;
    orders[id].priceStr = new_price_str;
    orders[id].volume = new_volume;
    
    // Update timestamp if losing time priority
    if (!volume_decreased_only) {
        orders[id].timestamp = g_time++;
    }
    
    // If price changed, try to match
    if (price_changed) {
        match_order(orders[id]);
    }
    
    // Re-add to book if still has volume
    if (orders.find(id) != orders.end() && orders[id].volume > 0) {
        if (volume_decreased_only && queue_position >= 0) {
            // Restore to exact same position
            if (orders[id].isBuy) {
                auto& dq = book.bids[orders[id].price];
                dq.insert(dq.begin() + queue_position, id);
            } else {
                auto& dq = book.asks[orders[id].price];
                dq.insert(dq.begin() + queue_position, id);
            }
        } else {
            // Goes to back of queue (lost time priority)
            add_order_to_book(book, orders[id]);
        }
    } else if (orders.find(id) != orders.end() && orders[id].volume == 0) {
        orders.erase(id);
    }
}

vector<string> dump_order_book(string& symbol) {
    vector<string> lines;
    Book& book = books[symbol];
    
    // Collect bid levels
    vector<pair<string, int>> bid_levels;
    for (auto& [price, order_ids] : book.bids) {
        int total_volume = 0;
        string price_str;
        for (int oid : order_ids) {
            total_volume += orders[oid].volume;
            if (price_str.empty()) {
                price_str = orders[oid].priceStr;
            }
        }
        if (total_volume > 0) {
            bid_levels.push_back({price_str, total_volume});
        }
    }
    
    // Collect ask levels
    vector<pair<string, int>> ask_levels;
    for (auto& [price, order_ids] : book.asks) {
        int total_volume = 0;
        string price_str;
        for (int oid : order_ids) {
            total_volume += orders[oid].volume;
            if (price_str.empty()) {
                price_str = orders[oid].priceStr;
            }
        }
        if (total_volume > 0) {
            ask_levels.push_back({price_str, total_volume});
        }
    }
    
    if (bid_levels.empty() && ask_levels.empty()) {
        return lines;
    }
    
    lines.push_back("===" + symbol + "===");
    
    size_t max_rows = max(bid_levels.size(), ask_levels.size());
    for (size_t i = 0; i < max_rows; i++) {
        ostringstream row;
        
        if (i < bid_levels.size()) {
            row << bid_levels[i].first << "," << bid_levels[i].second;
        } else {
            row << ",";
        }
        
        row << ",";
        
        if (i < ask_levels.size()) {
            row << ask_levels[i].first << "," << ask_levels[i].second;
        } else {
            row << ",";
        }
        
        lines.push_back(row.str());
    }
    
    return lines;
}

vector<string> run(vector<string> const& input) {
    // Reset state
    output.clear();
    books.clear();
    orders.clear();
    g_time = 0;
    
    // Process commands
    for (string& line : input) {
        auto cmd = split(line);
        if (cmd.empty()) continue;
        
        if (cmd[0] == "INSERT") {
            handle_insert(cmd);
        } else if (cmd[0] == "AMEND") {
            handle_amend(cmd);
        } else if (cmd[0] == "PULL") {
            handle_pull(cmd);
        }
    }
    
    // Dump order books in alphabetical order
    vector<string> symbols;
    for (auto& [symbol, book] : books) {
        symbols.push_back(symbol);
    }
    sort(symbols.begin(), symbols.end());
    
    for (string& symbol : symbols) {
        auto lines = dump_order_book(symbol);
        output.insert(output.end(), lines.begin(), lines.end());
    }
    
    return output;
}