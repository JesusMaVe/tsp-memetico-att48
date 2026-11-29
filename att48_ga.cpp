// att48_ga.cpp — Algoritmo Genético para el TSP (instancia att48, TSPLIB)
//
// Compilar:  g++ -O2 -std=c++17 att48_ga.cpp -o att48_ga
// Ejecutar:  ./att48_ga [instancia.tsp] [opciones]   (./att48_ga --help)

#include <algorithm>
#include <ctime>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <string>
#include <vector>

using namespace std;

// ---------------------------------------------------------------------------
// Tipos
// ---------------------------------------------------------------------------
using City = int;
// Un tour es una permutación completa de las n ciudades, con la ciudad 0 fija
// en la posición 0 (el recorrido es un ciclo, así que fijar el inicio es válido).
using Tour = vector<City>;
using Population = vector<Tour>;

// ---------------------------------------------------------------------------
// Parámetros del algoritmo genético, ajustados empíricamente para att48 con
// 30 semillas por configuración: ver ajuste/resultados.md (python3 ajuste/ajuste.py).
// ---------------------------------------------------------------------------
struct Parameters {
    int    populationSize  = 100;   // tamaño de la población
    int    maxGenerations  = 3000;  // máximo de generaciones
    int    tournamentSize  = 3;     // tamaño del torneo de selección
    int    eliteCount      = 2;     // mejores individuos que pasan intactos
    double crossoverRate   = 0.80;  // probabilidad de cruce (OX)
    double mutationRate    = 0.50;  // probabilidad de mutación por hijo
    double localSearchRate = 0.10;  // probabilidad de aplicar 2-opt a un hijo
    int    stallGenerations = 500;  // paro tras N generaciones sin mejora (0 = sin límite)
    int    seed            = 1;
    bool   quiet           = false; // sin progreso por generación
};

// Resultado de una corrida del AG.
struct Result {
    Tour      tour;
    long long length;
    int       bestGeneration;  // generación en que se halló el mejor (0 = población inicial)
    int       generationsRun;  // generaciones ejecutadas antes de parar
    double    seconds;
};

// ---------------------------------------------------------------------------
// Distancias definidas por TSPLIB
// ---------------------------------------------------------------------------
// Pseudo-euclidiana "ATT": es la que usa la instancia att48.
int attDistance(long long dx, long long dy) {
    double raw = sqrt((double)(dx * dx + dy * dy) / 10.0);
    long long rounded = (long long)floor(raw + 0.5); // nint(raw)
    return (rounded < raw) ? (int)(rounded + 1) : (int)rounded;
}

// Euclidiana redondeada "EUC_2D": por si se usa otra instancia.
int euclideanDistance(long long dx, long long dy) {
    return (int)floor(sqrt((double)(dx * dx + dy * dy)) + 0.5);
}

// ---------------------------------------------------------------------------
// Instancia TSP: lee un archivo TSPLIB y precalcula la matriz de distancias
// ---------------------------------------------------------------------------
class TspInstance {
public:
    bool load(const string& path);
    int  size() const { return dimension; }
    int  distance(int a, int b) const { return dist[a][b]; }
    const string& edgeWeightType() const { return edgeWeight; }

    // Longitud de un tour (ciclo cerrado: se vuelve a la ciudad inicial).
    long long tourLength(const Tour& tour) const;

    // Lee un archivo .opt.tour y devuelve su longitud (para validar).
    long long loadTourFileLength(const string& path) const;

private:
    void buildDistanceMatrix();
    static string trim(string s);

    int dimension = 0;
    vector<int> coordX, coordY;
    vector<vector<int>> dist;
    string edgeWeight;
};

bool TspInstance::load(const string& path) {
    ifstream file(path);
    if (!file) {
        cerr << "No se pudo abrir: " << path << "\n";
        return false;
    }

    // Cabecera: "CLAVE : VALOR", hasta llegar a NODE_COORD_SECTION.
    string line;
    while (getline(file, line)) {
        size_t colon = line.find(':');
        if (colon != string::npos) {
            string key   = trim(line.substr(0, colon));
            string value = trim(line.substr(colon + 1));
            if (key == "DIMENSION") {
                try { dimension = stoi(value); } catch (const exception&) { dimension = 0; }
            }
            if (key == "EDGE_WEIGHT_TYPE")  edgeWeight = value;
        }
        if (line.find("NODE_COORD_SECTION") != string::npos) break;
    }

    if (dimension < 3) {
        cerr << "DIMENSION invalida o ausente en " << path << "\n";
        return false;
    }
    if (edgeWeight != "ATT" && edgeWeight != "EUC_2D") {
        cerr << "EDGE_WEIGHT_TYPE no soportado en " << path << ": '" << edgeWeight
             << "' (solo ATT o EUC_2D)\n";
        return false;
    }

    // Sección de coordenadas: "índice x y".
    coordX.resize(dimension);
    coordY.resize(dimension);
    vector<bool> seen(dimension, false);
    for (int i = 0; i < dimension; ++i) {
        int index;
        if (!(file >> index) || index < 1 || index > dimension || seen[index - 1] ||
            !(file >> coordX[index - 1] >> coordY[index - 1])) {
            cerr << "NODE_COORD_SECTION mal formada en " << path << "\n";
            return false;
        }
        seen[index - 1] = true;
    }

    buildDistanceMatrix();
    return true;
}

void TspInstance::buildDistanceMatrix() {
    dist.assign(dimension, vector<int>(dimension, 0));
    for (int i = 0; i < dimension; ++i) {
        for (int j = 0; j < dimension; ++j) {
            long long dx = coordX[i] - coordX[j];
            long long dy = coordY[i] - coordY[j];
            dist[i][j] = (edgeWeight == "ATT")
                             ? attDistance(dx, dy)
                             : euclideanDistance(dx, dy);
        }
    }
}

long long TspInstance::tourLength(const Tour& tour) const {
    long long length = 0;
    for (int i = 0; i < dimension; ++i)
        length += dist[tour[i]][tour[(i + 1) % dimension]];
    return length;
}

long long TspInstance::loadTourFileLength(const string& path) const {
    ifstream file(path);
    if (!file) return -1;

    string line;
    while (getline(file, line))
        if (line.find("TOUR_SECTION") != string::npos) break;

    // Solo se acepta si es una permutación de 1..n; si no, se ignora el archivo.
    Tour tour;
    vector<bool> seen(dimension, false);
    int city;
    while (file >> city && city != -1) {
        if (city < 1 || city > dimension || seen[city - 1]) return -1;
        seen[city - 1] = true;
        tour.push_back(city - 1);
    }
    return (int)tour.size() == dimension ? tourLength(tour) : -1;
}

string TspInstance::trim(string s) {
    // Incluye '\r' para aceptar archivos con fin de línea de Windows (CRLF).
    size_t first = s.find_first_not_of(" \t\r");
    size_t last  = s.find_last_not_of(" \t\r");
    if (first == string::npos) return "";
    return s.substr(first, last - first + 1);
}

// ---------------------------------------------------------------------------
// Algoritmo genético
// ---------------------------------------------------------------------------
class GeneticAlgorithm {
public:
    GeneticAlgorithm(const TspInstance& instance, Parameters params);

    // Evoluciona la población. knownOptimum (<= 0 si se desconoce) solo se usa
    // para imprimir el gap: nunca para decidir cuándo parar.
    Result solve(long long knownOptimum);

private:
    const TspInstance& tsp;
    Parameters params;
    mt19937 rng;

    // --- utilidades aleatorias ---
    int  randomIndex(int n);              // entero uniforme en [0, n)
    bool randomChance(double probability); // true con la probabilidad dada

    // --- generación de la población inicial ---
    Tour randomTour();                    // permutación aleatoria
    Tour nearestNeighborTour();           // heurística golosa del vecino más cercano

    // --- operadores genéticos ---
    Tour orderedCrossover(const Tour& parent1, const Tour& parent2);
    void mutate(Tour& tour);
    void twoOpt(Tour& tour);              // búsqueda local

    // --- ciclo evolutivo ---
    vector<long long> evaluate(const Population& population);
    int selectByTournament(const vector<long long>& fitness);
    Population elitistSurvivors(const Population& population,
                                const vector<long long>& fitness);
    Tour createOffspring(const Population& population,
                         const vector<long long>& fitness);
};

GeneticAlgorithm::GeneticAlgorithm(const TspInstance& instance, Parameters p)
    : tsp(instance), params(p), rng(p.seed) {}

int GeneticAlgorithm::randomIndex(int n) {
    return uniform_int_distribution<int>(0, n - 1)(rng);
}

bool GeneticAlgorithm::randomChance(double probability) {
    return uniform_real_distribution<double>(0.0, 1.0)(rng) < probability;
}

Tour GeneticAlgorithm::randomTour() {
    Tour tour(tsp.size());
    tour[0] = 0;
    for (int i = 1; i < tsp.size(); ++i) tour[i] = i;
    shuffle(tour.begin() + 1, tour.end(), rng); // baraja todo menos la ciudad 0
    return tour;
}

Tour GeneticAlgorithm::nearestNeighborTour() {
    Tour tour;
    vector<bool> visited(tsp.size(), false);

    int current = 0;
    tour.push_back(current);
    visited[current] = true;

    while ((int)tour.size() < tsp.size()) {
        int next = -1;
        for (int city = 0; city < tsp.size(); ++city) {
            if (visited[city]) continue;
            if (next == -1 || tsp.distance(current, city) < tsp.distance(current, next))
                next = city;
        }
        tour.push_back(next);
        visited[next] = true;
        current = next;
    }
    return tour;
}

// Ordered Crossover (OX): conserva el orden relativo de ambos padres y evita
// ciudades repetidas. Trabaja sobre las posiciones 1..n-1 (la 0 es fija).
Tour GeneticAlgorithm::orderedCrossover(const Tour& parent1, const Tour& parent2) {
    const int genes = tsp.size() - 1;

    // Extrae las ciudades permutables (posiciones 1..n-1).
    vector<City> a(parent1.begin() + 1, parent1.end());
    vector<City> b(parent2.begin() + 1, parent2.end());

    int start = randomIndex(genes);
    int end   = randomIndex(genes);
    if (start > end) swap(start, end);

    // 1) Copia el segmento [start, end] del padre 1.
    vector<City> child(genes, -1);
    vector<bool> used(tsp.size(), false);
    for (int i = start; i <= end; ++i) {
        child[i] = a[i];
        used[a[i]] = true;
    }

    // 2) Rellena el resto recorriendo el padre 2 en orden circular.
    int fillPos = (end + 1) % genes;
    int readPos = (end + 1) % genes;
    for (int step = 0; step < genes; ++step) {
        City city = b[readPos];
        if (!used[city]) {
            child[fillPos] = city;
            used[city] = true;
            fillPos = (fillPos + 1) % genes;
        }
        readPos = (readPos + 1) % genes;
    }

    // Reconstruye el tour completo anteponiendo la ciudad 0.
    Tour tour;
    tour.push_back(0);
    tour.insert(tour.end(), child.begin(), child.end());
    return tour;
}

void GeneticAlgorithm::mutate(Tour& tour) {
    if (!randomChance(params.mutationRate)) return;

    const int genes = tsp.size() - 1;
    int i = 1 + randomIndex(genes);
    int j = 1 + randomIndex(genes);

    if (randomIndex(2) == 0) {
        swap(tour[i], tour[j]);                       // intercambia dos ciudades
    } else {
        if (i > j) swap(i, j);
        reverse(tour.begin() + i, tour.begin() + j + 1); // invierte un segmento
    }
}

// 2-opt: invierte segmentos mientras mejore la longitud. Es la búsqueda local
// que convierte al AG en un algoritmo memético.
void GeneticAlgorithm::twoOpt(Tour& tour) {
    bool improved = true;
    while (improved) {
        improved = false;
        for (int i = 0; i < tsp.size() - 1; ++i) {
            for (int j = i + 1; j < tsp.size(); ++j) {
                City a = tour[i];
                City b = tour[i + 1];
                City c = tour[j];
                City d = tour[(j + 1) % tsp.size()];

                long long oldEdges = tsp.distance(a, b) + tsp.distance(c, d);
                long long newEdges = tsp.distance(a, c) + tsp.distance(b, d);

                if (newEdges < oldEdges) {
                    reverse(tour.begin() + i + 1, tour.begin() + j + 1);
                    improved = true;
                }
            }
        }
    }
}

vector<long long> GeneticAlgorithm::evaluate(const Population& population) {
    vector<long long> fitness(population.size());
    for (size_t i = 0; i < population.size(); ++i)
        fitness[i] = tsp.tourLength(population[i]);
    return fitness;
}

int GeneticAlgorithm::selectByTournament(const vector<long long>& fitness) {
    int best = randomIndex((int)fitness.size());
    for (int i = 1; i < params.tournamentSize; ++i) {
        int candidate = randomIndex((int)fitness.size());
        if (fitness[candidate] < fitness[best]) best = candidate;
    }
    return best;
}

Population GeneticAlgorithm::elitistSurvivors(const Population& population,
                                              const vector<long long>& fitness) {
    // Índices de la población ordenados por fitness (los mejores primero).
    vector<int> order(population.size());
    iota(order.begin(), order.end(), 0);
    partial_sort(order.begin(), order.begin() + params.eliteCount, order.end(),
                 [&](int a, int b) { return fitness[a] < fitness[b]; });

    Population survivors;
    survivors.reserve(params.populationSize);
    for (int e = 0; e < params.eliteCount; ++e)
        survivors.push_back(population[order[e]]);
    return survivors;
}

Tour GeneticAlgorithm::createOffspring(const Population& population,
                                       const vector<long long>& fitness) {
    Tour child = population[selectByTournament(fitness)];

    if (randomChance(params.crossoverRate)) {
        Tour other = population[selectByTournament(fitness)];
        child = orderedCrossover(child, other);
    }

    mutate(child);
    if (randomChance(params.localSearchRate)) twoOpt(child);

    return child;
}

Result GeneticAlgorithm::solve(long long knownOptimum) {
    // Tiempo de CPU del proceso: no lo afectan otras tareas ni la suspensión del equipo.
    const clock_t startTime = clock();
    auto cpuSeconds = [&] { return double(clock() - startTime) / CLOCKS_PER_SEC; };

    // Población inicial: un individuo goloso + el resto aleatorios.
    Population population(params.populationSize);
    population[0] = nearestNeighborTour();
    for (int i = 1; i < params.populationSize; ++i)
        population[i] = randomTour();

    vector<long long> fitness = evaluate(population);

    int bestIndex = min_element(fitness.begin(), fitness.end()) - fitness.begin();
    Result result{population[bestIndex], fitness[bestIndex], 0, 0, 0.0};
    long long initialLength = result.length;

    for (int generation = 1; generation <= params.maxGenerations; ++generation) {
        Population next = elitistSurvivors(population, fitness);

        while ((int)next.size() < params.populationSize)
            next.push_back(createOffspring(population, fitness));

        population = std::move(next);
        fitness = evaluate(population);
        result.generationsRun = generation;

        bestIndex = min_element(fitness.begin(), fitness.end()) - fitness.begin();
        if (fitness[bestIndex] < result.length) {
            result.length = fitness[bestIndex];
            result.tour = population[bestIndex];
            result.bestGeneration = generation;
        }

        if (!params.quiet && (generation % 100 == 0 || generation == params.maxGenerations)) {
            double seconds = cpuSeconds();
            cout << "gen " << setw(5) << generation
                 << " | mejor " << setw(7) << result.length;
            if (knownOptimum > 0)
                cout << " | gap " << fixed << setprecision(2)
                     << 100.0 * (result.length - knownOptimum) / knownOptimum << " %";
            cout << " | " << fixed << setprecision(1) << seconds << " s CPU\n";
        }

        // Paro por estancamiento: el AG no conoce el óptimo.
        if (params.stallGenerations > 0 &&
            generation - result.bestGeneration >= params.stallGenerations)
            break;
    }

    result.seconds = cpuSeconds();
    cout << "\nInicial (vecino mas cercano): " << initialLength << "\n";
    cout << "Mejor hallado en la generacion " << result.bestGeneration
         << "; se ejecutaron " << result.generationsRun << " de " << params.maxGenerations
         << " (" << fixed << setprecision(2) << result.seconds << " s de CPU)\n";
    return result;
}

// ---------------------------------------------------------------------------
// Línea de comandos
// ---------------------------------------------------------------------------
static void printUsage(const Parameters& d) {
    cerr << "Uso: att48_ga [instancia.tsp] [opciones]\n"
         << "  --seed N    semilla aleatoria                 (" << d.seed << ")\n"
         << "  --pop N     tamano de la poblacion, >= 2       (" << d.populationSize << ")\n"
         << "  --gens N    maximo de generaciones, >= 1       (" << d.maxGenerations << ")\n"
         << "  --stall N   parar tras N gens sin mejora, 0=no (" << d.stallGenerations << ")\n"
         << "  --ts N      tamano del torneo, >= 1            (" << d.tournamentSize << ")\n"
         << "  --elite N   elitismo, 0 <= N < pop             (" << d.eliteCount << ")\n"
         << "  --pc X      probabilidad de cruce OX, [0,1]    (" << d.crossoverRate << ")\n"
         << "  --pm X      probabilidad de mutacion, [0,1]    (" << d.mutationRate << ")\n"
         << "  --pls X     probabilidad de 2-opt, [0,1]       (" << d.localSearchRate << ")\n"
         << "  --quiet     no imprimir el progreso por generacion\n"
         << "  --help      mostrar esta ayuda\n";
}

// Lee argumentos; devuelve false ante una opción desconocida o un valor inválido.
static bool parseArgs(int argc, char** argv, string& instancePath, Parameters& p) {
    for (int i = 1; i < argc; ++i) {
        string arg = argv[i];
        if (arg == "--quiet") { p.quiet = true; continue; }
        if (arg.rfind("--", 0) != 0) { instancePath = arg; continue; }
        if (i + 1 >= argc) return false;
        string value = argv[++i];
        try {
            size_t used = 0;
            if      (arg == "--seed")  p.seed             = stoi(value, &used);
            else if (arg == "--pop")   p.populationSize   = stoi(value, &used);
            else if (arg == "--gens")  p.maxGenerations   = stoi(value, &used);
            else if (arg == "--stall") p.stallGenerations = stoi(value, &used);
            else if (arg == "--ts")    p.tournamentSize   = stoi(value, &used);
            else if (arg == "--elite") p.eliteCount       = stoi(value, &used);
            else if (arg == "--pc")    p.crossoverRate    = stod(value, &used);
            else if (arg == "--pm")    p.mutationRate     = stod(value, &used);
            else if (arg == "--pls")   p.localSearchRate  = stod(value, &used);
            else return false;
            if (used != value.size()) return false;
        } catch (const exception&) {
            return false;
        }
    }
    auto inUnit = [](double x) { return x >= 0.0 && x <= 1.0; };
    return p.populationSize >= 2 && p.maxGenerations >= 1 && p.stallGenerations >= 0 &&
           p.tournamentSize >= 1 && p.eliteCount >= 0 && p.eliteCount < p.populationSize &&
           inUnit(p.crossoverRate) && inUnit(p.mutationRate) && inUnit(p.localSearchRate);
}

// att48.tsp -> att48.opt.tour (en el mismo directorio que la instancia).
static string optimalTourPath(const string& instancePath) {
    const string ext = ".tsp";
    bool hasExt = instancePath.size() >= ext.size() &&
                  instancePath.compare(instancePath.size() - ext.size(), ext.size(), ext) == 0;
    return (hasExt ? instancePath.substr(0, instancePath.size() - ext.size()) : instancePath) +
           ".opt.tour";
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main(int argc, char** argv) {
    string instancePath = "att48.tsp";
    Parameters params;
    for (int i = 1; i < argc; ++i)
        if (string(argv[i]) == "--help" || string(argv[i]) == "-h") {
            printUsage(Parameters{});
            return 0;
        }
    if (!parseArgs(argc, argv, instancePath, params)) {
        printUsage(Parameters{});
        return 1;
    }

    TspInstance instance;
    if (!instance.load(instancePath)) return 1;

    cout << "Instancia: " << instancePath
         << "  (n=" << instance.size() << ", " << instance.edgeWeightType() << ")\n";

    // Óptimo de referencia: solo para reportar el gap.
    string optPath = optimalTourPath(instancePath);
    long long knownOptimum = instance.loadTourFileLength(optPath);
    if (knownOptimum > 0)
        cout << "Optimo conocido (" << optPath << "): " << knownOptimum << "\n";
    else
        cout << "Optimo desconocido (" << optPath << " no existe o no es valido)\n";

    GeneticAlgorithm ga(instance, params);
    Result r = ga.solve(knownOptimum);

    cout << "\nMejor recorrido (longitud " << r.length << "):\n";
    for (size_t i = 0; i < r.tour.size(); ++i)
        cout << r.tour[i] + 1 << (i + 1 == r.tour.size() ? "\n" : " ");
    if (knownOptimum > 0)
        cout << "Gap final vs optimo: " << fixed << setprecision(4)
             << 100.0 * (r.length - knownOptimum) / knownOptimum << " %\n";

    // Línea final para scripts (ajuste/ajuste.py).
    cout << "RESULT seed=" << params.seed << " best=" << r.length
         << " gen_best=" << r.bestGeneration << " gens=" << r.generationsRun
         << " time=" << fixed << setprecision(4) << r.seconds << " tour=";
    for (size_t i = 0; i < r.tour.size(); ++i)
        cout << r.tour[i] + 1 << (i + 1 == r.tour.size() ? "\n" : ",");
    return 0;
}
