#ifndef RAY_HPP
#define RAY_HPP

#include "pd.hpp"
#include "../primitivas/primitiva.hpp"
#include "../image.hpp"
#include "../escena.hpp"
#include <vector>

class Ray {
public:
    PD origen;
    PD direccion;

    Ray(PD origenIn, PD direccionIn);

    bool intersecta(const Escena& escena, PD& puntoInterseccionOut, Emision& emisionOut, CoeficientesMedio coeficientesMedio) const;
};

void preprocesarMedios(Escena& escena);

#endif // RAY_HPP
