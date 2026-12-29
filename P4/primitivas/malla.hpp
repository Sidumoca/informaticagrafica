#ifndef MALLA_HPP
#define MALLA_HPP

#include "primitiva.hpp"
#include "triangulo.hpp"
#include "../geometria/pd.hpp"
#include "../geometria/ray.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <vector>

class Malla : public Primitiva {
public:
    // Permite comparar el recorrido lineal con el recorrido acelerado.
    static bool usarBVH; //para comparar tiempos

    Malla(const std::string& rutaModelo, PD escala, PD posicion, PD rotacion, bool suavizado, Emision emisionIn, Reflectancia reflectanciaIn, CoeficientesMedio coeficientesMedioIn, float indiceRefraccionIn);
    ~Malla() override = default;

    Malla(const Malla&) = delete;
    Malla& operator=(const Malla&) = delete;

    bool intersecta(const Ray& ray, PD& puntoInterseccionOut, PD& normalOut) const override;
    bool estaCargada() const { return !triangulos.empty(); }

private:
    struct TrianguloMalla {
        Triangulo triangulo;
        PD n1, n2, n3; //normales de los vertices
    };

    struct NodoBVH {
        std::array<float, 3> minimo{};
        std::array<float, 3> maximo{};
        std::size_t inicio = 0;
        std::size_t cantidad = 0;
        int izquierdo = -1;
        int derecho = -1;

        bool esHoja() const { return izquierdo < 0 && derecho < 0; }
    };

    std::vector<TrianguloMalla> triangulos;
    std::vector<NodoBVH> nodosBVH;
    std::vector<std::size_t> indicesBVH;
    bool suavizado;

    void cargarModelo(const std::string& rutaModelo, PD escala, PD posicion, PD rotacion);
    void construirEscena();
    int construirNodoBVH(std::size_t inicio, std::size_t fin);
    bool cajaInterseca(const NodoBVH& nodo, const Ray& ray, float distanciaMaxima) const;
    PD interpolarNormal(const TrianguloMalla& t, const PD& punto) const;
};

#endif // MALLA_HPP
