// A variant is a second shape of a pack model, such as a fridge with its doors open
// or a curtain drawn back. It is a pack model of its own whose properties name the
// model it stands in for (variant_of) and where it sits relative to it (variant_offset_m).

// Moves the model so that its origin is its own floor centre, as every pack model
// must be, and returns [dimensions_m, offset_m]: the offset puts it back where it
// was built, relative to the origin of the closed model.
export function recentre(meshes){
 const all=meshes.flatMap(m=>m.pos);
 const low=[0,1,2].map(i=>Math.min(...all.map(p=>p[i]))),high=[0,1,2].map(i=>Math.max(...all.map(p=>p[i])));
 const round=v=>Math.round(v*1e4)/1e4;
 const offset=[round((low[0]+high[0])/2),round(low[1]),round((low[2]+high[2])/2)];
 for(const p of all)for(let i=0;i<3;i++)p[i]-=offset[i];
 return [high.map((v,i)=>round(v-low[i])),offset];
}
