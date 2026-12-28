#include "malla.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <algorithm>
#include <limits>

using namespace std;
 
bool Malla::usarBVH = true;
 
Malla::Malla(const string& rutaObj, float escala, PD posicion, bool suavizado, Emision emisionIn, Reflectancia reflectanciaIn, CoeficientesMedio coeficientesMedioIn, float indiceRefraccionIn)
    :Primitiva(emisionIn, reflectanciaIn, coeficientesMedioIn, indiceRefraccionIn), suavizado(suavizado){
    if(!posicion.isPoint()) cerr << "La posicion de la malla debe ser un punto." << endl;
 
    cargarObj(rutaObj, escala, posicion);
    if(!triangulos.empty()) construirEscena();
}
 
Malla::~Malla(){
    // if(escenaEmbree) rtcReleaseScene(escenaEmbree);
    // if(device) rtcReleaseDevice(device);
}
 
void Malla::cargarObj(const string& rutaObj, float escala, PD posicion){
    ifstream fichero(rutaObj);
    if(!fichero){
        cerr << "No se puede abrir el fichero de la malla: " << rutaObj << endl;
        return;
    }
 
    string linea;
    while(getline(fichero, linea)){
        istringstream entrada(linea);
        string tipo;
        entrada >> tipo;
 
        if(tipo == "v"){
            //TODO: vertices
        } else if(tipo == "vn"){
            //TODO: normales
        } else if(tipo == "f"){
            //TODO: caras
        }
    }
}
 
void Malla::construirEscena(){
    // device = rtcNewDevice(nullptr);
    // if(!device){
    //     cerr << "No se puede crear el device de embree" << endl;
    //     return;
    // }
    // escenaEmbree = rtcNewScene(device);
 
    // //TODO: geometria de triangulos
 
    // rtcCommitScene(escenaEmbree);
}
 
PD Malla::interpolarNormal(const TrianguloMalla& t, const PD& punto) const{
    //TODO
    return t.triangulo.normal;
}
 
bool Malla::intersecta(const Ray& ray, PD& puntoInterseccionOut, PD& normalOut) const{
    //TODO
    return false;
}
 