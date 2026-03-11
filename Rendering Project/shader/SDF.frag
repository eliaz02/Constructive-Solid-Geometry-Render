#version 430 core
out vec4 FragColor;

in vec2 vUv;

uniform vec2 u_resolution;
uniform float u_time;
uniform int u_nodeCount;
uniform vec3 u_cameraPos;
uniform vec3 u_cameraDir; // Forward vector
uniform vec3 u_cameraUp;
uniform vec3 u_cameraRight; 


// ==========================================
// DATA STRUCTURES
// ==========================================


struct Primitive {
    mat4 invTransform;
    vec4 color;
    vec4 params;
    int type;
     int padding[3];
};

struct Node {
    int child1;
    int child2;
    int isPrim1;
    int isPrim2;
    int op;
    int padding[3];
};

layout(std430, binding = 0) buffer PrimBuffer { Primitive primitives[]; };
layout(std430, binding = 1) buffer TreeBuffer { Node nodes[]; };

// Global: The index of the very last node added (the Root of the scene)
uniform int u_rootIndex;  

const int maxTreeSize = 256;

// ==========================================
// SDF PRIMITIVES
// ==========================================

float sdSphere(vec3 p, float s) {
    return length(p) - s;
}

float sdBox(vec3 p, vec3 b) {
    vec3 q = abs(p) - b;
    return length(max(q, 0.0)) + min(max(q.x, max(q.y, q.z)), 0.0);
}

float sdCylinder(vec3 p, vec2 h) {
    vec2 d = abs(vec2(length(p.xz), p.y)) - h;
    return min(max(d.x, d.y), 0.0) + length(max(d, 0.0));
}
vec4 mapPrimitive(int idx, vec3 p) {
    Primitive prim = primitives[idx];
    
    // Apply Inverse Transform (Assuming scale is baked into params in C++)
    vec3 localP = (prim.invTransform * vec4(p, 1.0)).xyz;

    float dist = 0.0;
    
    // Calculate Distance
    if(prim.type == 0)      dist = sdSphere(localP, prim.params.x);
    else if(prim.type == 1) dist = sdBox(localP, prim.params.xyz);
    else if(prim.type == 2) dist = sdCylinder(localP, prim.params.xy);
    else dist = 100.0;

    // Return Distance in .x and Color in .yzw
    return vec4(dist, prim.color.rgb);
}

// 2. Main Map Function - Returns (Distance, R, G, B)
vec4 map(vec3 p) {
    // Fallback for single object scene
    if(u_rootIndex < 0) {
        return mapPrimitive(0, p); 
    }

    // Cache stores vec4: (Distance, R, G, B)
    vec4 cache[maxTreeSize];

    for(int i = 0; i <= u_rootIndex; i++) {
        Node n = nodes[i];
        
        vec4 res1, res2;

        // --- RESOLVE CHILD 1 ---
        if(n.isPrim1 == 1) res1 = mapPrimitive(n.child1, p);
        else               res1 = cache[n.child1];

        // --- RESOLVE CHILD 2 ---
        if(n.isPrim2 == 1) res2 = mapPrimitive(n.child2, p);
        else               res2 = cache[n.child2];

        // --- PERFORM OPERATION ---
        vec4 result;
        
        if(n.op == 0) { 
            // UNION: min(d1, d2)
            // If d1 is closer, keep color of d1. Else d2.
            result = (res1.x < res2.x) ? res1 : res2;
        }
        else if(n.op == 1) { 
            // SUBTRACT: max(d1, -d2)
            // Note: -res2.x is the inverted distance of the cutter.
            // If the cutter surface (-d2) is the boundary, we take the cutter's color
            // (This makes the "hole" have the color of the object that cut it).
            if (res1.x > -res2.x) {
                result = res1; // Main object surface
            } else {
                result = vec4(-res2.x, res2.yzw); // Cutter surface
            }
        }
        else { 
            // INTERSECT: max(d1, d2)
            result = (res1.x > res2.x) ? res1 : res2;
        }

        cache[i] = result;
    }

    return cache[u_rootIndex];
}
// ==========================================
// RAY MARCHING & NORMAL
// ==========================================

// Calculate Normal using Finite Differences
vec3 calcNormal(vec3 p) {
    const float h = 0.0001;
    const vec2 k = vec2(1, -1);
    // We only need the .x component (distance) for normals
    return normalize(
        k.xyy * map(p + k.xyy * h).x +
        k.yyx * map(p + k.yyx * h).x +
        k.yxy * map(p + k.yxy * h).x +
        k.xxx * map(p + k.xxx * h).x
    );
}

void main() {
    vec2 uv = (gl_FragCoord.xy - 0.5 * u_resolution.xy) / u_resolution.y;

    vec3 ro = u_cameraPos;
    vec3 rd = normalize(u_cameraDir + uv.x * u_cameraRight + uv.y * u_cameraUp);

    float t = 0.0;
    int i = 0;
    bool hit = false;
    
    // We need to store the final result to get the color after the loop
    vec4 res = vec4(0.0);

    for(i = 0; i < 512; i++) {
        vec3 p = ro + t * rd;
        
        // Call map() which returns (dist, r, g, b)
        res = map(p);
        
        // Check distance (.x)
        if(res.x < 0.001) {
            hit = true;
            break;
        }
        if(t > 100.0) break;

        t += res.x;
    }

    if(hit) {
        vec3 p = ro + t * rd;
        vec3 normal = calcNormal(p);
        
        vec3 lightPos = vec3(2.0, 5.0, 3.0);
        vec3 lightDir = normalize(lightPos - p);
        
        float diff = max(dot(normal, lightDir), 0.0);
        vec3 ambient = vec3(0.1);
        
        // USE THE COLOR FROM THE MAP RESULT (.yzw)
        vec3 objectColor = res.yzw; 
        
        vec3 finalColor = objectColor * (diff + ambient);
        
        FragColor = vec4(finalColor, 1.0);
    } else {
        FragColor = vec4(0.1, 0.1, 0.1, 1.0); // Dark grey background
    }
}