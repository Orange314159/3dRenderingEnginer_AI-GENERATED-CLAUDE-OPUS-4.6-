#version 430 core
// ============================================================
//  raycast.glsl — Progressive GPU path tracer
//  BVH-accelerated triangle intersection + analytic Cornell Box
// ============================================================

#ifdef VERTEX_SHADER
layout(location = 0) in vec2 aPos;
void main() {
    gl_Position = vec4(aPos, 0.0, 1.0);
}
#endif

#ifdef FRAGMENT_SHADER
out vec4 FragColor;

// ---- Uniforms ----
uniform vec2  resolution;
uniform float time;
uniform int   frameCount;
uniform int   triCount;
uniform int   bvhNodeCount;

uniform mat4 invView;
uniform mat4 invProjection;
uniform mat4 meshModel;
uniform mat4 inverseMeshModel;

// ---- SSBOs ----
layout(std430, binding = 0) buffer TriangleBuffer {
    vec4 triData[]; // 7 vec4s per triangle
};
layout(std430, binding = 1) buffer BVHBuffer {
    vec4 bvhData[]; // 3 vec4s per node
};

// Accumulation image
layout(rgba32f, binding = 0) uniform image2D accumTex;

// ---- Constants ----
#define PI       3.14159265359
#define EPSILON  0.0005
#define MAX_BOUNCES 5
#define BVH_STACK_SIZE 32

const vec3  LIGHT_CENTER   = vec3(0.0, 2.49, -2.0);
const vec2  LIGHT_HALF     = vec2(0.5, 0.5);
const vec3  LIGHT_NORMAL   = vec3(0.0, -1.0, 0.0);
const vec3  LIGHT_EMISSION = vec3(20.0);
const float LIGHT_AREA     = 1.0; 

// ---- RNG ----
uint rngState;
uint pcgHash(uint v) {
    uint state = v * 747796405u + 2891336453u;
    uint word  = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}
float rand() {
    rngState = pcgHash(rngState);
    return float(rngState) / 4294967296.0;
}

// ---- Structures ----
struct Ray {
    vec3 origin;
    vec3 dir;
};
struct HitInfo {
    bool  hit;
    float t;
    vec3  pos;
    vec3  normal;
    vec3  albedo;
    vec3  emission;
    int   matID;
    float ior;
};

// ---- Helpers ----
vec3 cosineHemisphere(vec3 n) {
    float r1 = rand(), r2 = rand();
    float phi = 2.0 * PI * r1;
    float cosT = sqrt(r2), sinT = sqrt(1.0 - r2);
    vec3 w = n;
    vec3 a = (abs(w.x) > 0.9) ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 u = normalize(cross(a, w)), v = cross(w, u);
    return normalize(u * cos(phi) * sinT + v * sin(phi) * sinT + w * cosT);
}

float hitRect(vec3 ro, vec3 rd, int axis, float val, int axA, int axB, vec2 minAB, vec2 maxAB) {
    float denom = rd[axis];
    if (abs(denom) < 1e-8) return -1.0;
    float t = (val - ro[axis]) / denom;
    if (t < EPSILON) return -1.0;
    vec3 p = ro + rd * t;
    if (p[axA] >= minAB.x && p[axA] <= maxAB.x && p[axB] >= minAB.y && p[axB] <= maxAB.y) return t;
    return -1.0;
}

HitInfo intersectBox(vec3 ro, vec3 rd) {
    HitInfo h;
    h.hit = false; h.t = 1e30; h.pos = vec3(0.0); h.normal = vec3(0.0);
    h.albedo = vec3(1.0); h.emission = vec3(0.0); h.matID = 0; h.ior = 1.0;

    float t;
    t = hitRect(ro, rd, 1, 2.49, 0, 2, vec2(LIGHT_CENTER.x-LIGHT_HALF.x, LIGHT_CENTER.z-LIGHT_HALF.y), vec2(LIGHT_CENTER.x+LIGHT_HALF.x, LIGHT_CENTER.z+LIGHT_HALF.y));
    if (t > 0.0 && t < h.t) { h.hit = true; h.t = t; h.pos = ro+rd*t; h.normal = LIGHT_NORMAL; h.albedo = vec3(1.0); h.emission = LIGHT_EMISSION; }
    t = hitRect(ro, rd, 1, -1.5, 0, 2, vec2(-2.5, -5.0), vec2(2.5, 5.0));
    if (t > 0.0 && t < h.t) { h.hit = true; h.t = t; h.pos = ro+rd*t; h.normal = vec3(0.0, 1.0, 0.0); h.albedo = vec3(0.8); }
    t = hitRect(ro, rd, 1, 2.5, 0, 2, vec2(-2.5, -5.0), vec2(2.5, 5.0));
    if (t > 0.0 && t < h.t) { h.hit = true; h.t = t; h.pos = ro+rd*t; h.normal = vec3(0.0, -1.0, 0.0); h.albedo = vec3(0.8); }
    t = hitRect(ro, rd, 0, -2.5, 1, 2, vec2(-1.5, -5.0), vec2(2.5, 5.0));
    if (t > 0.0 && t < h.t) { h.hit = true; h.t = t; h.pos = ro+rd*t; h.normal = vec3(1.0, 0.0, 0.0); h.albedo = vec3(0.7, 0.1, 0.1); }
    t = hitRect(ro, rd, 0, 2.5, 1, 2, vec2(-1.5, -5.0), vec2(2.5, 5.0));
    if (t > 0.0 && t < h.t) { h.hit = true; h.t = t; h.pos = ro+rd*t; h.normal = vec3(-1.0, 0.0, 0.0); h.albedo = vec3(0.1, 0.7, 0.1); }
    t = hitRect(ro, rd, 2, -5.0, 0, 1, vec2(-2.5, -1.5), vec2(2.5, 2.5));
    if (t > 0.0 && t < h.t) { h.hit = true; h.t = t; h.pos = ro+rd*t; h.normal = vec3(0.0, 0.0, 1.0); h.albedo = vec3(0.8); }
    return h;
}

bool hitTriangle(vec3 ro, vec3 rd, vec3 v0, vec3 v1, vec3 v2, out float ot, out float ou, out float ov) {
    vec3 e1 = v1 - v0, e2 = v2 - v0, pvec = cross(rd, e2);
    float det = dot(e1, pvec);
    if (abs(det) < 1e-8) return false;
    float invDet = 1.0 / det;
    vec3 tvec = ro - v0;
    ou = dot(tvec, pvec) * invDet;
    if (ou < 0.0 || ou > 1.0) return false;
    vec3 qvec = cross(tvec, e1);
    ov = dot(rd, qvec) * invDet;
    if (ov < 0.0 || ou + ov > 1.0) return false;
    ot = dot(e2, qvec) * invDet;
    return ot > EPSILON;
}

bool hitAABB(vec3 ro, vec3 invRd, vec3 bmin, vec3 bmax, float tMax) {
    vec3 t0 = (bmin - ro) * invRd, t1 = (bmax - ro) * invRd;
    vec3 tmin = min(t0, t1), tmax = max(t0, t1);
    float enter = max(max(tmin.x, tmin.y), tmin.z), exit_ = min(min(tmax.x, tmax.y), tmax.z);
    return enter <= exit_ && exit_ >= 0.0 && enter < tMax;
}

HitInfo traceBVH(vec3 ro, vec3 rd) {
    HitInfo best;
    best.hit = false; best.t = 1e30; best.pos = vec3(0.0); best.normal = vec3(0.0);
    best.albedo = vec3(0.6, 0.75, 0.9); best.emission = vec3(0.0); best.matID = 0; best.ior = 1.0;

    if (triCount == 0 || bvhNodeCount == 0) return best;

    vec3 invRd = 1.0 / rd;
    int stack[BVH_STACK_SIZE];
    int sp = 0;
    stack[sp++] = 0;

    while (sp > 0) {
        int idx = stack[--sp];
        vec4 d0 = bvhData[idx * 3 + 0], d1 = bvhData[idx * 3 + 1], d2 = bvhData[idx * 3 + 2];
        vec3 bmin = d0.xyz, bmax = d1.xyz;
        int Lidx = floatBitsToInt(d0.w), Ridx = floatBitsToInt(d1.w);
        int tStart = floatBitsToInt(d2.x), tCount = floatBitsToInt(d2.y);

        if (!hitAABB(ro, invRd, bmin, bmax, best.t)) continue;

        if (Lidx == -1) {
            for (int i = 0; i < tCount; i++) {
                int triIdx = tStart + i;
                vec3 v0 = triData[triIdx * 7 + 0].xyz, v1 = triData[triIdx * 7 + 2].xyz, v2 = triData[triIdx * 7 + 4].xyz;
                float ht, hu, hv;
                if (hitTriangle(ro, rd, v0, v1, v2, ht, hu, hv)) {
                    if (ht < best.t) {
                        best.hit = true; best.t = ht; best.pos = ro + rd * ht;
                        vec3 n0 = triData[triIdx * 7 + 1].xyz, n1 = triData[triIdx * 7 + 3].xyz, n2 = triData[triIdx * 7 + 5].xyz;
                        best.normal = normalize(n0 * (1.0 - hu - hv) + n1 * hu + n2 * hv);
                        int mID = floatBitsToInt(triData[triIdx * 7 + 6].x);
                        best.matID = mID; best.albedo = vec3(0.6, 0.75, 0.9); best.emission = vec3(0.0);
                        if (mID == 1) { best.albedo = vec3(1.0); best.ior = 1.5; }
                        else if (mID == 2) { best.albedo = vec3(0.95); }
                        else if (mID == 3) { best.albedo = vec3(1.0); best.emission = vec3(10.0, 8.0, 5.0); }
                    }
                }
            }
        } else {
            if (sp < BVH_STACK_SIZE - 1) { 
                stack[sp++] = Lidx; stack[sp++] = Ridx; 
            }
        }
    }
    return best;
}

struct SceneHit { HitInfo info; int matID; float ior; };

SceneHit intersectScene(vec3 ro, vec3 rd) {
    SceneHit sh; sh.info = intersectBox(ro, rd); sh.matID = 0; sh.ior = 1.0;
    vec3 mRo = (inverseMeshModel * vec4(ro, 1.0)).xyz, mRd = normalize((inverseMeshModel * vec4(rd, 0.0)).xyz);
    HitInfo meshHit = traceBVH(mRo, mRd);
    if (meshHit.hit) {
        vec3 worldPos = (meshModel * vec4(meshHit.pos, 1.0)).xyz;
        float worldT = length(worldPos - ro);
        if (worldT < sh.info.t) {
            sh.info = meshHit; sh.info.pos = worldPos; sh.info.t = worldT;
            sh.info.normal = normalize(mat3(transpose(inverseMeshModel)) * meshHit.normal);
            sh.matID = meshHit.matID; sh.ior = meshHit.ior;
        }
    }
    return sh;
}

bool isOccluded(vec3 ro, vec3 rd, float maxDist) {
    float t;
    t = hitRect(ro, rd, 1, -1.5, 0, 2, vec2(-2.5, -5.0), vec2(2.5, 5.0)); if (t > 0.0 && t < maxDist) return true;
    t = hitRect(ro, rd, 1, 2.5, 0, 2, vec2(-2.5, -5.0), vec2(2.5, 5.0)); if (t > 0.0 && t < maxDist) return true;
    t = hitRect(ro, rd, 0, -2.5, 1, 2, vec2(-1.5, -5.0), vec2(2.5, 5.0)); if (t > 0.0 && t < maxDist) return true;
    t = hitRect(ro, rd, 0, 2.5, 1, 2, vec2(-1.5, -5.0), vec2(2.5, 5.0)); if (t > 0.0 && t < maxDist) return true;
    t = hitRect(ro, rd, 2, -5.0, 0, 1, vec2(-2.5, -1.5), vec2(2.5, 2.5)); if (t > 0.0 && t < maxDist) return true;
    vec3 mRo = (inverseMeshModel * vec4(ro, 1.0)).xyz, mRd = normalize((inverseMeshModel * vec4(rd, 0.0)).xyz);
    HitInfo mh = traceBVH(mRo, mRd);
    if (mh.hit) {
        vec3 wp = (meshModel * vec4(mh.pos, 1.0)).xyz;
        if (length(wp - ro) < maxDist) return true;
    }
    return false;
}

vec3 sampleDirectLight(vec3 hitPos, vec3 hitNormal, vec3 albedo) {
    vec3 s = LIGHT_CENTER + vec3((rand()-0.5)*2.0*LIGHT_HALF.x, 0.0, (rand()-0.5)*2.0*LIGHT_HALF.y);
    vec3 toL = s-hitPos; float dist2=dot(toL,toL), dist=sqrt(dist2); vec3 L=toL/dist;
    float cosH=dot(hitNormal,L), cosL=dot(LIGHT_NORMAL,-L);
    if (cosH<=0.0 || cosL<=0.0) return vec3(0.0);
    if (isOccluded(hitPos+hitNormal*EPSILON, L, dist-2.0*EPSILON)) return vec3(0.0);
    return (albedo/PI)*LIGHT_EMISSION*cosH*cosL*LIGHT_AREA/dist2;
}

float schlick(float cosTheta, float ior) {
    float r0 = (1.0-ior)/(1.0+ior); r0=r0*r0;
    return r0 + (1.0-r0)*pow(1.0-cosTheta, 5.0);
}

vec3 pathTrace(Ray ray) {
    vec3 color = vec3(0.0), throughput = vec3(1.0);
    for (int b = 0; b < MAX_BOUNCES; b++) {
        SceneHit sh = intersectScene(ray.origin, ray.dir);
        if (!sh.info.hit) { color += throughput * vec3(0.01); break; }
        HitInfo hit = sh.info;
        if (b == 0) color += throughput * hit.emission;
        if (hit.emission.r > 0.0) break;
        bool entering = dot(hit.normal, ray.dir) < 0.0;
        vec3 n = entering ? hit.normal : -hit.normal;
        if (sh.matID == 0) { // Diffuse
            color += throughput * sampleDirectLight(hit.pos, n, hit.albedo);
            ray.dir = cosineHemisphere(n); throughput *= hit.albedo;
        } else if (sh.matID == 1) { // Glass
            float ior = entering ? (1.0/1.5) : 1.5;
            float cosT = min(dot(-ray.dir, n), 1.0), sinT = sqrt(1.0-cosT*cosT);
            if (ior*sinT > 1.0 || schlick(cosT, ior) > rand()) { ray.dir = reflect(ray.dir, n); }
            else { ray.dir = refract(ray.dir, n, ior); }
            throughput *= hit.albedo;
        } else if (sh.matID == 2) { // Mirror
            ray.dir = reflect(ray.dir, n); throughput *= hit.albedo;
        } else if (sh.matID == 3) {
            if (b > 0) color += throughput * hit.emission;
            break;
        }
        ray.origin = hit.pos + ray.dir * EPSILON;
        if (b >= 2) {
            float p = max(max(throughput.r, throughput.g), throughput.b);
            if (rand() > p) break; throughput /= p;
        }
    }
    return max(color, vec3(0.0));
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    uint pixelIdx = uint(pixel.y) * uint(resolution.x) + uint(pixel.x);
    rngState = pcgHash(pixelIdx ^ pcgHash(uint(frameCount) * 719393u));
    vec2 j = vec2(rand(), rand()) - 0.5;
    vec2 uv = (vec2(pixel) + 0.5 + j) / resolution * 2.0 - 1.0;
    vec4 vP = invProjection * vec4(uv, -1.0, 1.0); vP = vec4(vP.xyz / vP.w, 1.0);
    vec3 rO = (invView * vec4(0.0, 0.0, 0.0, 1.0)).xyz, rD = normalize((invView * vec4(normalize(vP.xyz), 0.0)).xyz);
    vec3 s_ = pathTrace(Ray(rO, rD));
    float lum = dot(s_, vec3(0.2126, 0.7152, 0.0722));
    if (lum > 30.0) s_ *= 30.0 / lum;
    vec4 prev = imageLoad(accumTex, pixel);
    vec4 acc = (frameCount == 0) ? vec4(s_, 1.0) : (prev + vec4(s_, 1.0));
    imageStore(accumTex, pixel, acc);
    vec3 res = acc.rgb / max(acc.a, 1.0);
    res = res / (res + vec3(1.0));
    res = pow(res, vec3(1.0 / 2.2));
    FragColor = vec4(res, 1.0);
}
#endif
