#include "plano.hpp"
#include <iostream>

Plano::Plano(float distanciaIn, PD normalIn, Emision emisionIn, Reflectancia reflectanciaIn, CoeficientesMedio coeficientesMedioIn, float indiceRefraccionIn)
	:Primitiva(emisionIn, reflectanciaIn, coeficientesMedioIn, indiceRefraccionIn)
	,distancia(distanciaIn){ 
    if(normalIn.isPoint()) std::cerr << "La normal del plano debe ser una dirección." << std::endl; 
    //normalizo normal porsiaca
    this->normal = normalIn/normalIn.module();
}

bool Plano::intersecta(const Ray& ray, PD& puntoInterseccionOut, PD& normalOut) const{
    bool hay_interseccion=false;
    if(normal.dot(ray.direccion)!=0){
        PD origenVector(ray.origen[0], ray.origen[1], ray.origen[2], 0); // convertir origen en vector para esta operación
        float t = -((normal.dot(origenVector))+distancia)/(normal.dot(ray.direccion));
        if (t>=0){
            puntoInterseccionOut=ray.origen+(t*ray.direccion);
            hay_interseccion=true;
        }
    }
    normalOut = this->normal;
    return hay_interseccion;
}
