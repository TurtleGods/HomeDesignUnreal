// Pendant lamp: thin metal shade as a hollow turned form, glowing bulb, cord and ceiling cup, 380 x 790 x 380
const white=material({name:'white enamel',color:[.8,.8,.78],roughness:.3});
const chrome=material({name:'chrome',color:[.75,.75,.76],roughness:.08,metallic:1});
const light=material({name:'bulb',color:[1,.82,.6],glow:5});
// The profile runs up the outside and back down the inside, ending where it began, so the shade has thickness and is open below.
lathe({name:'shade',material:white,profile:[[190,0],[190,6],[150,120],[60,200],[30,255],[30,262],[26,262],[26,255],[56,198],[146,118],[186,6],[186,0],[190,0]],segments:96});
lathe({name:'lamp holder',material:chrome,profile:[[0,205],[20,205],[24,212],[24,285],[14,300],[0,300]]});
lathe({name:'bulb',material:light,profile:[[0,120],[18,124],[30,138],[33,155],[28,178],[18,206],[0,206]]});
// A cone of light from the bulb; the shade is 380 across and 262 high without its cord.
lightAt({kind:'spot',at:[0,118,0],angle:70,lumens:600,kelvin:3000,shade:[380,262]});
tube({name:'cord',material:chrome,path:[[0,299,0],[0,771,0]],radius:2.5,segments:10});
lathe({name:'ceiling cup',material:white,profile:[[0,770],[6,770],[45,776],[50,784],[50,790],[0,790]]});
