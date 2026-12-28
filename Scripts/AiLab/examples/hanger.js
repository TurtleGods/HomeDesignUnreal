// Wooden clothes hanger with a steel hook and trouser bar, 430 x 230 x 24
const beech=material({name:'beech',texture:surface({kind:'wood',color:[.6,.4,.24],second:[.4,.24,.13],scale:5}),roughness:.45});
const steel=material({name:'steel',color:[.6,.6,.62],roughness:.25,metallic:1});
// The arms fall away from the neck in one bent piece.
sweep({name:'arms',material:beech,path:[[-210.7,62,0],[-90,118,0],[0,136,0],[90,118,0],[210.7,62,0]],width:24,thickness:20,radius:8,bend:60,wide:[0,0,1]});
tube({name:'trouser bar',material:beech,path:[[-172,75,0],[-172,8,0],[172,8,0],[172,75,0]],radius:8,bend:14});
// The hook rises from the neck, passes round behind the bar and ends on its other side.
const arc=[];for(let i=0;i<=20;i++){const a=(-60+i*12)*Math.PI/180;arc.push([22*Math.cos(a),205.5+22*Math.sin(a),0]);}
tube({name:'hook',material:steel,path:[[0,132,0],[0,170,0],...arc],radius:2.5,segments:10});
hookAt([0,225,0]);
