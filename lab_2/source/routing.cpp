#include "routing.h"
#include "metrics.h" // euclidean_distance icin gerekli
#include "Node.h"
#include "DiGraph.h"

#include <vector>
#include <string>
#include <algorithm>
#include <cmath>
#include <omp.h>
#include <limits>

// ---------------------------------------------------------
// YARDIMCI FONKSIYONLAR & YAPILAR
// ---------------------------------------------------------

struct Candidate {
    Node* node;
    double distance;
};

// Yolun toplam uzunlugunu hesaplar
[[nodiscard]] double calculate_path_length(std::vector<Node*> const &path){
    double sum = 0.0;
    if (path.size() <= 1) {
        return sum;
    }
    for (std::size_t i = 1; i < path.size(); ++i) {
        sum += euclidean_distance(path[i - 1], path[i]);
    }
    return sum;
}

// Node metadata'sini (renk ve en kisa yol bilgisi) guvenli sekilde gunceller.
void update_node_metadata(Node* node, std::vector<Node*>& current_path, std::string const& color){
    omp_set_lock(&(node->lck)); // Kilitle
    
    node->plot_color = color; // Renk guncelle

    // Bu dugume daha once hic gelinmemisse VEYA yeni yol daha kisaysa guncelle
    if (node->tmp_shortest_path_from_source.empty() || 
        calculate_path_length(current_path) < calculate_path_length(node->tmp_shortest_path_from_source)) {
        
        node->tmp_shortest_path_from_source = current_path;
    } else {
        // Eger dugumde zaten daha kisa bir yol bilgisi varsa, bizim yolumuzu o kisa yolla degistir (Optimization)
        current_path = node->tmp_shortest_path_from_source;
    }

    omp_unset_lock(&(node->lck)); // Kilidi ac
}

// ---------------------------------------------------------
// 5a) SEQUENTIAL GREEDY PATH SEARCH
// ---------------------------------------------------------
std::vector<Node*> sequential_greedy_path_search(Node* const source_ptr, Node* const target_ptr, std::string marking_color, std::vector<Node*> path_prefix){

    // Kaynak ve hedef ayniysa
    if (source_ptr == target_ptr){
        path_prefix.push_back(source_ptr);
        return path_prefix;
    }

    Node* currentNode = source_ptr;
    std::vector<Node*> currentNode_path = path_prefix;
    currentNode_path.push_back(currentNode);
    
    // Ilk dugumun metadata islemi
    update_node_metadata(currentNode, currentNode_path, marking_color);

    while (currentNode != target_ptr){
        double current_distance = euclidean_distance(currentNode, target_ptr);
        std::vector<Candidate> candidates;

        // Komsulari topla
        // DUZELTME: get_out_edges() direkt Node* doner. edge->get_target() KALDIRILDI.
        for(Node* successor : currentNode->get_out_edges()){
            candidates.push_back({successor, euclidean_distance(successor, target_ptr)});
        }

        // Cikmaz sokak
        if(candidates.empty()){
            return {}; 
        }

        // Sirala: Mesafeye gore artan, esitse ID'ye gore artan
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b){
            if(std::abs(a.distance - b.distance) < 1e-9){
                return a.node->get_id() < b.node->get_id();
            }
            return a.distance < b.distance;
        });

        // Greedy kurali: En iyi aday bile mesafeyi iyilestirmiyorsa dur
        if(candidates[0].distance >= current_distance){
            return {}; 
        }

        // Ilerle
        currentNode = candidates[0].node;
        currentNode_path.push_back(currentNode);

        // Metadata guncelle
        update_node_metadata(currentNode, currentNode_path, marking_color);
    }
    
    return currentNode_path;
}

// ---------------------------------------------------------
// 5b) PARALLEL GREEDY PATH SEARCH (Worker)
// ---------------------------------------------------------
void parallel_search_worker(Node* current, Node* target, std::vector<Node*> path, std::vector<Node*>& best_global_path, omp_lock_t& global_lck){
    
    // Hedefe ulasana kadar dongu
    while (current != target) {
        update_node_metadata(current, path, "orange");

        double current_dist = euclidean_distance(current, target);
        std::vector<Candidate> candidates;

        // DUZELTME: get_out_edges() direkt Node* doner.
        for (Node* successor : current->get_out_edges()) {
            
            // Dongu kontrolu: Ayni yol uzerinde geri donmeyi engelle
            bool visited = false;
            for(auto* n : path) if(n == successor) visited = true;
            if(!visited) {
                candidates.push_back({successor, euclidean_distance(successor, target)});
            }
        }

        if (candidates.empty()) return;

        // Sirala
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b){
            if (std::abs(a.distance - b.distance) < 1e-9){
                return a.node->get_id() < b.node->get_id();
            }
            return a.distance < b.distance;
        });

        // 2. ve 3. en iyi adaylar icin Task olustur
        for (size_t i = 1; i < std::min<size_t>(candidates.size(), 3); ++i) {
            if (candidates[i].distance <= current_dist) { 
                std::vector<Node*> branch_path = path;
                branch_path.push_back(candidates[i].node);
                
                // Recursive task
                #pragma omp task firstprivate(branch_path) shared(best_global_path, global_lck)
                {
                    parallel_search_worker(candidates[i].node, target, branch_path, best_global_path, global_lck);
                }
            }
        }

        // Ana thread en iyi adayla (candidates[0]) devam eder
        if (candidates[0].distance > current_dist && candidates[0].node != target) return;
        
        current = candidates[0].node;
        path.push_back(current);
    }

    // Hedef bulundu
    if (current == target) {
        update_node_metadata(current, path, "orange");
        
        omp_set_lock(&global_lck);
        if(best_global_path.empty() || calculate_path_length(path) < calculate_path_length(best_global_path)){
            best_global_path = path;
        }
        omp_unset_lock(&global_lck);
    }
}

// ---------------------------------------------------------
// 5b) PARALLEL GREEDY PATH SEARCH (Main)
// ---------------------------------------------------------
std::vector<Node*> parallel_greedy_path_search(DiGraph const &D, Node* const source_ptr, Node* const target_ptr){
    if (source_ptr == target_ptr) return {source_ptr};

    std::vector<Node*> best_path;
    omp_lock_t global_lck;
    omp_init_lock(&global_lck);

    #pragma omp parallel
    {
        #pragma omp single
        {
            // Kok taski baslat
            #pragma omp task shared(best_path, global_lck)
            parallel_search_worker(source_ptr, target_ptr, {source_ptr}, best_path, global_lck);
        }
    }

    omp_destroy_lock(&global_lck);

    // Temizlik (Cleanup)
    // DUZELTME: get_nodes() vector dondugu icin [id, node] binding kaldirildi.
    for(Node* node : D.get_nodes()) {
        node->tmp_shortest_path_from_source.clear();
    }

    return best_path;
}