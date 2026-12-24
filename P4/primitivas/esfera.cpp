#include "esfera.hpp"
#include <cmath>
#include <iostream>

Esfera::Esfera(PD centroIn, float radioIn, Emision emisionIn, Reflectancia reflectanciaIn, CoeficientesMedio coeficientesMedioIn, float indiceRefraccionIn)
	:Primitiva(emisionIn, reflectanciaIn, coeficientesMedioIn, indiceRefraccionIn)
	,centro(centroIn), radio(radioIn)
{ if(!centroIn.isPoint()) std::cerr << "El centro de la esfera debe ser un punto" << std::endl; }

	
bool Esfera::intersecta(const Ray& ray, PD& puntoInterseccionOut, PD& normalOut) const{
	PD aux = (ray.origen - this->centro);
	float a = 1; //t^2*|d^2| //modulo de d al cuadrado, es unitario asi que 1
	float b = 2*(ray.direccion.dot(aux)); // 2td · (o-c)
	float auxModule = aux.module();
	float c = auxModule*auxModule - this->radio*this->radio; //|o-c|^2 - r^2  
	float discriminante = b*b - 4*a*c;
	if (discriminante < 0) return false;

	float raiz = std::sqrt(discriminante);
	float t1 = (-b - raiz) / (2*a);
	float t2 = (-b + raiz) / (2*a);
	float t = (t1 >= 1e-6f) ? t1 : t2;
	if (t < 1e-6f) return false; //para atras no los cuento

	puntoInterseccionOut = ray.origen + ray.direccion * t;
	
	aux = puntoInterseccionOut - this->centro;
	normalOut = aux/aux.module();
	return true;
	
}

//TODO: aprender bien como van las formulas de este
float Esfera::longitudInterior(const PD& o, const PD& w, float dMax) const{
    const PD oc = o - centro;
    const float b = oc.dot(w);
    const PD q = oc - w * b;
    const float disc = radio * radio - q.dot(q);
    if (disc <= 0.0f) return 0.0f;

    const float s  = std::sqrt(disc);
    const float t0 = std::max(-b - s, 0.0f);
    const float t1 = std::min(-b + s, dMax);
    return t1 > t0 ? t1 - t0 : 0.0f;
}

bool Esfera::contiene(const Primitiva& otra) const{
    const Esfera* e = dynamic_cast<const Esfera*>(&otra);
    if (e == nullptr || !(radio > e->radio)) return false;
    return (e->centro - centro).module() + e->radio <= radio + 1e-4f;
}

bool Esfera::contienePunto(const PD& p) const{
    const PD d = p - centro;
    return d.dot(d) < radio * radio;
}

