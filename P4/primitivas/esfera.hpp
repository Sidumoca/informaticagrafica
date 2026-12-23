#ifndef ESFERA_HPP
#define ESFERA_HPP

#include "primitiva.hpp"
#include "../geometria/pd.hpp"
#include "../geometria/ray.hpp"

class Esfera : public Primitiva {
public:
	PD centro;
	float radio;

	Esfera(PD centroIn, float radioIn, Emision emisionIn, Reflectancia reflectanciaIn, CoeficientesMedio coeficientesMedioIn, float indiceRefraccionIn);
	float longitudInterior(const PD& o, const PD& w, float dMax) const override;
	bool contiene(const Primitiva& otra) const override;
	bool contienePunto(const PD& p) const override;
	bool intersecta(const Ray& ray, PD& puntoInterseccionOut, PD& normalOut) const override;
}; 

#endif // ESFERA_HPP