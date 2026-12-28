// Free-standing clothes rail: two posts on feet, a round bar and a low bar that braces them, 1000 x 1520 x 420
const black=material({name:'black steel',color:[.015,.015,.016],roughness:.5,metallic:.4});
for(const s of [-1,1]){
  box({name:'foot',material:black,size:[30,25,420],center:[s*485,12.5,0],radius:3});
  box({name:'post',material:black,size:[25,1496,25],center:[s*485,772,0],radius:3});
}
// Clothes hang from the upper bar, 25 mm thick. The lower bar is far enough down for shirts.
tube({name:'hanging bar',material:black,path:[[-480,1500,0],[480,1500,0]],radius:12.5});
tube({name:'brace',material:black,path:[[-480,200,0],[480,200,0]],radius:8});
railAt({length:930,top:1512.5,z:0});
