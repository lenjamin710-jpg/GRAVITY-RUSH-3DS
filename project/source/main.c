#include <3ds.h>
#include <math.h>
#include <stdbool.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>

#define W 400
#define H 240
#define PI 3.14159265f
static float stereo_eye=0.0f;
static float yaw_sin=0.0f, yaw_cos=1.0f;
typedef struct { float x,y,z; } V3;
typedef struct { uint8_t r,g,b; } Color;
typedef struct { V3 p; Color c; } Vertex;
static float depthbuf[W*H];
static float px, pz, player_y, vy, vx=0.0f, vz=0.0f, yaw=0.0f;
static float gravity_dir_yaw=0.0f, gravity_dir_pitch=1.5707963f;
static bool gravity=false, dialogue=false;
static bool cinematic=true;
static int cinematic_frame=0;
static int dialogue_ticks=0;
static int opening_stage=0; /* 0: manzana, 1: despertar con Dusty, 2: juego */
static float apple_y=5.8f;
static float camera_y=2.4f;
static float camera_pitch=0.28f;
static float cinematic_focal=190.0f;
static int line=0, mission=0;
static int chapter_stage=0, dialogue_end=5, dialogue_after_stage=-1, navi_hp=3;
static bool dumpster_exit=false;
static float attack_flash=0.0f;
static float child_x=5.6f, child_z=-7.4f;
static float anim_time=0.0f;
static float night_amount(void){
    /* Ciclo visual lento: amanecer, dia, atardecer y noche. */
    float phase=anim_time*0.0008f;
    return 0.5f-0.5f*cosf(phase);
}
static float house_fall_progress=0.0f;
static float house_resist=0.0f;
static float move_amount=0.0f;
static float walk_vx=0.0f, walk_vz=0.0f;
static bool crystals[3]={false,false,false};
static int crystal_count=0;
static int gem_pickup_flash=0, gem_pickup_index=0;
static int render_distance=15, loading_frames=0;
static bool shadows_enabled=true, wind_enabled=true, footsteps_enabled=true;
static float step_timer=0.0f;
static float landing_pose=0.0f, gravity_flash=0.0f;
static float gravity_charge=0.0f, landing_dust=0.0f;
static float gravity_camera_roll=0.0f, gravity_camera_zoom=0.0f;
static int step_count=0;
static int16_t step_pcm[1102];
static ndspWaveBuf step_wave;
static bool audio_ready=false;
static const char *talk[]={
 "KAT: Donde estoy...? Que lugar tan extrano.",
 "DUSTY: Miau.",
 "KAT: Estoy bien...? No recuerdo como llegue aqui.",
 "KAT: No recuerdo nada. Primero debo orientarme.",
 "KAT: No recuerdo nada. Primero debo orientarme.",
 "KAT: Ese gato... me esta siguiendo. Tu hiciste esto?",
 "AUJEAN: Tu! Necesito ayuda. Mi hijo, Eugie, sigue ahi abajo.",
 "KAT: Tranquilo. Lo encontrare y lo traere de vuelta.",
 "AUJEAN: Algo horrible aparecio entre las casas. Por favor, date prisa.",
 "TUTORIAL: MUEVETE CON EL CIRCLE PAD O LA CRUCETA.",
 "TUTORIAL: PULSA B PARA SALTAR.",
 "DUSTY: Miau... Una luz envuelve a Kat. Su poder despierta.",
 "KAT: Esa criatura debe ser un Nevi. Voy a apartarlo del camino.",
 "TUTORIAL: ACERCATE Y PULSA A PARA ATACAR.",
 "KAT: Ya esta a salvo. Tengo que encontrar al hijo del anciano.",
 "NEVI: La criatura retrocede entre la tormenta.",
 "EUGIE: Me encontraste! Pense que no podria salir de aqui.",
 "EUGIE: Espera... esa es nuestra casa! Se esta moviendo!",
 "KAT: No te alejes! Voy a intentar detenerla!",
 "EUGIE: No... nuestro hogar... Ya no esta.",
 "AUJEAN: Mi casa... Todo lo que teniamos... Que has hecho?",
 "KAT: Yo solo queria ayudar... No se como detenerlo.",
 "KAT: Una puerta...? No estaba ahi antes. Que habra detras?",
 "KAT: No puedo quedarme. Tengo que escapar de aqui.",
 "DUSTY: Miau...",
 "CAPITULO 1: La puerta misteriosa.",
 "KAT: Dusty... creo que quieres que te siga. Vamos, ensename el camino.",
 "DUSTY: Miau! (Dusty corre hacia unas escaleras entre los escombros.)",
 "KAT: Es la unica salida. Subire por aqui hasta llegar a la ciudad."
};
static const char *objectives[]={
 "OBJETIVO: Explora la plaza.",
 "OBJETIVO: Prueba el salto y la gravedad.",
 "OBJETIVO: Llega hasta la torre.",
 "CAPITULO 1: Primer contacto - prueba completada."
};

static V3 v3(float x,float y,float z){ V3 v={x,y,z}; return v; }
static Color rgb(int r,int g,int b){ Color c={(uint8_t)r,(uint8_t)g,(uint8_t)b}; return c; }
static Color lit(Color c,float light){
    /* Iluminacion por bandas: sombra ambiental, tono medio y luz calida. */
    float r=(float)c.r*light*1.045f;
    float g=(float)c.g*light*1.015f;
    float b=(float)c.b*light*0.965f;
    Color out={(uint8_t)fminf(255.0f,r),(uint8_t)fminf(255.0f,g),(uint8_t)fminf(255.0f,b)};
    return out;
}
static Color toon_band(Color c,int band){
    static const float levels[6]={0.60f,0.82f,0.94f,0.70f,1.08f,0.52f};
    return lit(c,levels[band%6]);
}

static V3 sub(V3 a,V3 b){ return v3(a.x-b.x,a.y-b.y,a.z-b.z); }
static V3 cross(V3 a,V3 b){ return v3(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x); }
static float dot(V3 a,V3 b){ return a.x*b.x+a.y*b.y+a.z*b.z; }

static bool project(V3 p,float eye,float *x,float *y,float *z){
    float sn=yaw_sin, cs=yaw_cos;
    float dx=p.x-px, dz=p.z-pz;
    /* Camara tercera persona: fija detras de Kat (+Z), mirando hacia delante (-Z).
       El objetivo queda centrado en Kat; la inclinacion no introduce un gran
       desplazamiento vertical artificial al inicio. */
    float rx=dx*cs-dz*sn;
    float rz=dx*sn+dz*cs;
    float camz=8.0f-rz;
    float camy=(p.y-camera_y)*0.94f-rz*camera_pitch;
    float depth=camz-0.18f*camy;
    if(depth<0.25f) return false;
    float focal=cinematic_focal+gravity_camera_zoom;
    float sx=W*0.5f+(rx-stereo_eye)*focal/depth;
    float sy=H*0.53f-camy*focal/depth;
    /* Inclinacion muy sutil de la camara durante impulsos laterales:
       comunica la direccion de la gravedad sin marear ni girar el HUD. */
    float cr=cosf(gravity_camera_roll), sr=sinf(gravity_camera_roll);
    float ox=sx-W*0.5f, oy=sy-H*0.53f;
    *x=W*0.5f+ox*cr-oy*sr;
    *y=H*0.53f+ox*sr+oy*cr;
    *z=depth;
    return true;
}
static void put(uint8_t *fb,int x,int y,Color c){
    if(x<0||x>=W||y<0||y>=H)return;
    int i=(x*H+(H-1-y))*3;
    fb[i]=c.b; fb[i+1]=c.g; fb[i+2]=c.r;
}
static float edge(float ax,float ay,float bx,float by,float x,float y){
    return (x-ax)*(by-ay)-(y-ay)*(bx-ax);
}
static void tri(uint8_t *fb,Vertex a,Vertex b,Vertex c,float eye){
    float ax,ay,az,bx,by,bz,cx,cy,cz;
    if(!project(a.p,eye,&ax,&ay,&az)||!project(b.p,eye,&bx,&by,&bz)||!project(c.p,eye,&cx,&cy,&cz))return;
    float area=edge(ax,ay,bx,by,cx,cy);
    if(fabsf(area)<0.001f)return;
    int minx=(int)fmaxf(0.0f,floorf(fminf(ax,fminf(bx,cx))));
    int maxx=(int)fminf((float)(W-1),ceilf(fmaxf(ax,fmaxf(bx,cx))));
    int miny=(int)fmaxf(0.0f,floorf(fminf(ay,fminf(by,cy))));
    int maxy=(int)fminf((float)(H-1),ceilf(fmaxf(ay,fmaxf(by,cy))));
    if(minx>maxx||miny>maxy)return;
    const float inv_area=1.0f/area;
    const float e0_dx=cy-by, e0_dy=bx-cx;
    const float e1_dx=ay-cy, e1_dy=cx-ax;
    const float e2_dx=by-ay, e2_dy=ax-bx;
    float row0=edge(bx,by,cx,cy,(float)minx+0.5f,(float)miny+0.5f);
    float row1=edge(cx,cy,ax,ay,(float)minx+0.5f,(float)miny+0.5f);
    float row2=edge(ax,ay,bx,by,(float)minx+0.5f,(float)miny+0.5f);
    for(int y=miny;y<=maxy;y++){
        float e0=row0,e1=row1,e2=row2;
        for(int x=minx;x<=maxx;x++){
            if((area>0.0f && e0>=0.0f && e1>=0.0f && e2>=0.0f) ||
               (area<0.0f && e0<=0.0f && e1<=0.0f && e2<=0.0f)){
                float w0=e0*inv_area,w1=e1*inv_area,w2=e2*inv_area;
                float z=w0*az+w1*bz+w2*cz;
                int k=x+y*W;
                if(z<depthbuf[k]){
                    depthbuf[k]=z;
                    Color col=rgb((int)(w0*a.c.r+w1*b.c.r+w2*c.c.r),
                                  (int)(w0*a.c.g+w1*b.c.g+w2*c.c.g),
                                  (int)(w0*a.c.b+w1*b.c.b+w2*c.c.b));
                    put(fb,x,y,col);
                }
            }
            e0+=e0_dx;e1+=e1_dx;e2+=e2_dx;
        }
        row0+=e0_dy;row1+=e1_dy;row2+=e2_dy;
    }
}
static void quad(uint8_t *fb,V3 a,V3 b,V3 c,V3 d,Color col){
    Vertex A={a,col},B={b,col},C={c,col},D={d,col};
    tri(fb,A,B,C,0); tri(fb,A,C,D,0);
}
static void box(uint8_t *fb,float x,float y,float z,float sx,float sy,float sz,Color c){
    V3 p[8]={
      {x-sx/2,y,z-sz/2},{x+sx/2,y,z-sz/2},{x+sx/2,y+sy,z-sz/2},{x-sx/2,y+sy,z-sz/2},
      {x-sx/2,y,z+sz/2},{x+sx/2,y,z+sz/2},{x+sx/2,y+sy,z+sz/2},{x-sx/2,y+sy,z+sz/2}};
    int faces[6][4]={{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{3,2,6,7},{4,5,1,0}};
    for(int i=0;i<6;i++){
        Color fc=toon_band(c,i);
        Vertex a={p[faces[i][0]],fc},b={p[faces[i][1]],fc},d={p[faces[i][2]],fc},e={p[faces[i][3]],fc};
        tri(fb,a,b,d,0);tri(fb,a,d,e,0);
    }
}

static void box_lean(uint8_t *fb,float x,float y,float z,float sx,float sy,float sz,float angle,Color c){
    V3 p[8]={
      {x-sx/2,y,z-sz/2},{x+sx/2,y,z-sz/2},{x+sx/2,y+sy,z-sz/2},{x-sx/2,y+sy,z-sz/2},
      {x-sx/2,y,z+sz/2},{x+sx/2,y,z+sz/2},{x+sx/2,y+sy,z+sz/2},{x-sx/2,y+sy,z+sz/2}};
    float cy=y+sy*0.5f, cs=cosf(angle), sn=sinf(angle);
    for(int i=0;i<8;i++){float dx=p[i].x-x,dy=p[i].y-cy;p[i].x=x+dx*cs-dy*sn;p[i].y=cy+dx*sn+dy*cs;}
    int faces[6][4]={{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{3,2,6,7},{4,5,1,0}};
    for(int i=0;i<6;i++){
        Color fc=toon_band(c,i);
        Vertex a={p[faces[i][0]],fc},b={p[faces[i][1]],fc},d={p[faces[i][2]],fc},e={p[faces[i][3]],fc};
        tri(fb,a,b,d,0);tri(fb,a,d,e,0);
    }
}
static void ellipsoid(uint8_t *fb,float cx,float cy,float cz,float rx,float ry,float rz,Color col){
    /* Malla low-poly optimizada para el rasterizador por software de 3DS. */
    const int rings=2, sides=6;
    for(int j=0;j<rings;j++){
        float a0=-1.5707963f+PI*(float)j/(float)rings;
        float a1=-1.5707963f+PI*(float)(j+1)/(float)rings;
        for(int i=0;i<sides;i++){
            float b0=2.0f*PI*(float)i/(float)sides;
            float b1=2.0f*PI*(float)(i+1)/(float)sides;
            V3 p0=v3(cx+rx*cosf(a0)*cosf(b0),cy+ry*sinf(a0),cz+rz*cosf(a0)*sinf(b0));
            V3 p1=v3(cx+rx*cosf(a0)*cosf(b1),cy+ry*sinf(a0),cz+rz*cosf(a0)*sinf(b1));
            V3 p2=v3(cx+rx*cosf(a1)*cosf(b1),cy+ry*sinf(a1),cz+rz*cosf(a1)*sinf(b1));
            V3 p3=v3(cx+rx*cosf(a1)*cosf(b0),cy+ry*sinf(a1),cz+rz*cosf(a1)*sinf(b0));
            Color band=toon_band(col,j<2?0:(j<4?2:4));
            Vertex A={p0,band},B={p1,band},C={p2,band},D={p3,band};
            tri(fb,A,B,C,0); tri(fb,A,C,D,0);
        }
    }
}


/* Manzana de la cinematica: malla propia de alta resolucion, con cintura,
   hombros anchos y una pequena hendidura en la parte superior. */
static void draw_opening_apple(uint8_t *fb,float cy,int frame){
    const int rings=14, sides=20;
    const float spin=(float)frame*0.018f;
    const float cs=cosf(spin), sn=sinf(spin);
    for(int j=0;j<rings;j++){
        float t0=-1.5707963f+PI*(float)j/(float)rings;
        float t1=-1.5707963f+PI*(float)(j+1)/(float)rings;
        for(int i=0;i<sides;i++){
            float a0=2.0f*PI*(float)i/(float)sides;
            float a1=2.0f*PI*(float)(i+1)/(float)sides;
            float ts[2]={t0,t1}, as[2]={a0,a1};
            V3 p[4];
            int k=0;
            for(int q=0;q<2;q++)for(int w=0;w<2;w++){
                float t=ts[q], a=as[w];
                float st=sinf(t), ct=cosf(t);
                float shoulder=1.0f+0.16f*ct-0.08f*st;
                float radius=0.53f*ct*shoulder;
                float yy=cy+0.61f*st;
                /* Hundimiento central en la corona superior e inferior. */
                if(st>0.82f) yy-=0.075f*((st-0.82f)/0.18f)*(1.0f-0.25f*cosf(5.0f*a));
                if(st< -0.88f) yy+=0.035f*((-st-0.88f)/0.12f);
                float x=radius*cosf(a), z=radius*sinf(a);
                p[k++]=v3(-0.25f+x*cs-z*sn,yy,1.2f+x*sn+z*cs);
            }
            Color shade=toon_band(rgb(238,18,32),j<3?0:(j>10?3:1));
            Vertex A={p[0],shade},B={p[1],shade},C={p[3],shade},D={p[2],shade};
            tri(fb,A,B,C,0); tri(fb,A,C,D,0);
        }
    }
    /* Tallo y hoja giran junto con el fruto para que no parezcan separados. */
    float hx=-0.25f, hz=1.2f;
    float sx=hx+0.04f*cs, sz=hz+0.04f*sn;
    ellipsoid(fb,sx,cy+0.585f,sz,0.045f,0.13f,0.045f,rgb(104,65,35));
    ellipsoid(fb,sx+0.13f*cs,cy+0.64f,sz+0.13f*sn,0.19f,0.035f,0.085f,rgb(67,145,65));
    ellipsoid(fb,sx+0.13f*cs,cy+0.65f,sz+0.13f*sn,0.12f,0.012f,0.045f,rgb(123,184,83));
}


/* Transformacion de coordenadas locales de Kat para que mire hacia
   delante respecto a la camara, como en una camara de seguimiento. */
static void kat_point(float x,float z,float *wx,float *wz){
    float dx=x-px, dz=z-pz;
    float cs=yaw_cos, sn=yaw_sin;
    *wx=px+dx*cs+dz*sn;
    *wz=pz-dx*sn+dz*cs;
}
static void kat_ellipsoid(uint8_t *fb,float x,float y,float z,float rx,float ry,float rz,Color c){
    float wx,wz; kat_point(x,z,&wx,&wz);
    ellipsoid(fb,wx,y,wz,rx,ry,rz,c);
}
static void kat_box(uint8_t *fb,float x,float y,float z,float sx,float sy,float sz,Color c){
    float wx,wz; kat_point(x,z,&wx,&wz);
    box(fb,wx,y,wz,sx,sy,sz,c);
}

static void bench(uint8_t *fb,float x,float z){
    Color wood=rgb(105,61,48), iron=rgb(54,48,49);
    box(fb,x,0.48f,z,1.35f,0.12f,0.42f,wood);
    box(fb,x,0.88f,z-0.17f,1.35f,0.48f,0.12f,wood);
    box(fb,x-0.52f,0.05f,z,0.10f,0.48f,0.10f,iron);
    box(fb,x+0.52f,0.05f,z,0.10f,0.48f,0.10f,iron);
}
static void lamp(uint8_t *fb,float x,float z){
    box(fb,x,0.0f,z,0.12f,2.5f,0.12f,rgb(61,52,48));
    box(fb,x,2.45f,z,0.42f,0.22f,0.42f,rgb(83,65,53));
    ellipsoid(fb,x,2.78f,z,0.22f,0.28f,0.22f,rgb(238,196,123));
}
static void market_stall(uint8_t *fb,float x,float z,Color roof){
    box(fb,x,0.0f,z,2.45f,0.95f,1.25f,rgb(105,66,48));
    box(fb,x,0.95f,z,2.55f,0.10f,1.35f,rgb(177,126,83));
    box(fb,x,1.72f,z,2.85f,0.16f,1.65f,roof);
    box(fb,x-1.05f,1.0f,z,0.10f,0.85f,0.10f,rgb(74,55,48));
    box(fb,x+1.05f,1.0f,z,0.10f,0.85f,0.10f,rgb(74,55,48));
    box(fb,x,1.22f,z-0.70f,2.35f,0.34f,0.06f,rgb(218,184,132));
}
static void draw_npc(uint8_t *fb,float x,float z,float phase,Color coat,Color hair){
    /* Distancia configurable: limita el coste del rasterizador por software. */
    float dx=x-px, dz=z-pz;
    if(dx*dx+dz*dz>(float)(render_distance*render_distance))return;
    if(shadows_enabled)ellipsoid(fb,x,0.025f,z,0.22f,0.018f,0.14f,rgb(54,45,56));
    /* Habitante low-poly: cabeza, cabello, torso, brazos y piernas animadas. */
    float stride=3.2f+0.18f*sinf(phase);
    float walk=sinf(anim_time*stride+phase)*0.13f;
    float lift=fmaxf(0.0f,cosf(anim_time*stride+phase))*0.055f;
    Color skin=rgb(218,169,139), shadow=rgb(54,46,57);
    ellipsoid(fb,x-0.075f,0.30f+lift,z+walk,0.075f,0.25f,0.085f,shadow);
    ellipsoid(fb,x+0.075f,0.30f-lift,z-walk,0.075f,0.25f,0.085f,shadow);
    ellipsoid(fb,x,0.70f,z,0.205f,0.25f,0.16f,coat);
    ellipsoid(fb,x,0.77f,z-0.015f,0.15f,0.17f,0.145f,coat);
    ellipsoid(fb,x-0.205f,0.68f,z+walk*0.5f,0.075f,0.19f,0.08f,skin);
    ellipsoid(fb,x+0.205f,0.68f,z-walk*0.5f,0.075f,0.19f,0.08f,skin);
    ellipsoid(fb,x,1.08f,z-0.01f,0.155f,0.18f,0.14f,skin);
    ellipsoid(fb,x,1.205f,z+0.025f,0.17f,0.105f,0.15f,hair);
    ellipsoid(fb,x-0.14f,1.09f,z+0.015f,0.055f,0.19f,0.075f,hair);
    ellipsoid(fb,x+0.14f,1.09f,z+0.015f,0.055f,0.19f,0.075f,hair);
    /* ojos oscuros pequeños, integrados en la cara */
    float near_player=(dx*dx+dz*dz<16.0f)?1.0f:0.0f;
    float notice=near_player*(0.025f+0.018f*sinf(anim_time*1.2f+phase));
    ellipsoid(fb,x-0.052f+notice,1.095f,z-0.139f,0.022f,0.031f,0.012f,rgb(54,42,43));
    ellipsoid(fb,x+0.052f+notice,1.095f,z-0.139f,0.022f,0.031f,0.012f,rgb(54,42,43));
}
static void draw_sitting_npc(uint8_t *fb,float x,float z,float phase,Color coat,Color hair){
    /* Vecinos sentados en los bancos; respiracion y pequenos gestos, sin rutas extra. */
    float breathe=0.018f*sinf(anim_time*1.4f+phase);
    Color skin=rgb(218,169,139), dark=rgb(54,46,57);
    ellipsoid(fb,x-0.12f,0.25f,z+0.18f,0.09f,0.24f,0.10f,dark);
    ellipsoid(fb,x+0.12f,0.25f,z+0.18f,0.09f,0.24f,0.10f,dark);
    ellipsoid(fb,x,0.73f+breathe,z,0.21f,0.25f,0.16f,coat);
    ellipsoid(fb,x-0.20f,0.68f+breathe,z+0.02f,0.065f,0.18f,0.07f,skin);
    ellipsoid(fb,x+0.20f,0.68f+breathe,z+0.02f,0.065f,0.18f,0.07f,skin);
    ellipsoid(fb,x,1.08f+breathe,z-0.015f,0.15f,0.17f,0.14f,skin);
    ellipsoid(fb,x,1.20f+breathe,z+0.015f,0.17f,0.10f,0.15f,hair);
    ellipsoid(fb,x-0.052f,1.09f+breathe,z-0.145f,0.021f,0.029f,0.012f,rgb(54,42,43));
    ellipsoid(fb,x+0.052f,1.09f+breathe,z-0.145f,0.021f,0.029f,0.012f,rgb(54,42,43));
}
static void draw_old_man(uint8_t *fb){
    float x=2.7f,z=-1.8f;
    float breathe=0.025f*sinf(anim_time*1.7f);
    float gesture=fmaxf(0.0f,sinf(anim_time*1.25f+0.8f))*0.20f;
    ellipsoid(fb,x-0.07f,0.31f,z,0.075f,0.29f,0.08f,rgb(75,62,57));
    ellipsoid(fb,x+0.07f,0.31f,z,0.075f,0.29f,0.08f,rgb(75,62,57));
    ellipsoid(fb,x,0.76f+breathe,z,0.24f,0.34f,0.17f,rgb(105,112,124));
    ellipsoid(fb,x-0.25f,0.67f+breathe,z+0.025f,0.07f,0.25f,0.08f,rgb(188,151,126));
    ellipsoid(fb,x+0.25f,0.67f+gesture,z-0.08f,0.07f,0.25f,0.08f,rgb(188,151,126));
    ellipsoid(fb,x,1.23f+breathe,z,0.17f,0.19f,0.15f,rgb(207,168,143));
    ellipsoid(fb,x,1.34f+breathe,z+0.025f,0.18f,0.10f,0.16f,rgb(221,218,203));
    ellipsoid(fb,x-0.12f,1.19f+breathe,z+0.02f,0.07f,0.13f,0.08f,rgb(221,218,203));
    ellipsoid(fb,x+0.12f,1.19f+breathe,z+0.02f,0.07f,0.13f,0.08f,rgb(221,218,203));
    box(fb,x+0.36f,0.0f,z-0.02f,0.045f,0.94f,0.045f,rgb(91,62,45));
    ellipsoid(fb,x+0.36f,0.96f,z-0.02f,0.07f,0.07f,0.07f,rgb(178,143,95));
}
static void draw_child(uint8_t *fb){
    float x=child_x,z=child_z;
    float walk=chapter_stage>=13? sinf(anim_time*8.0f)*0.13f*move_amount:0.025f*sinf(anim_time*1.4f);
    float lift=chapter_stage>=13? fmaxf(0.0f,cosf(anim_time*8.0f))*0.075f*move_amount:0.0f;
    float bob=0.025f*sinf(anim_time*2.2f);
    ellipsoid(fb,x-0.06f,0.22f+lift,z+walk,0.06f,0.20f,0.06f,rgb(52,49,64));
    ellipsoid(fb,x+0.06f,0.22f+fmaxf(0.0f,-cosf(anim_time*8.0f))*0.075f*move_amount,z-walk,0.06f,0.20f,0.06f,rgb(52,49,64));
    ellipsoid(fb,x,0.57f+bob,z,0.17f,0.22f,0.13f,rgb(83,133,154));
    ellipsoid(fb,x-0.20f,0.57f+bob+walk*0.45f,z,0.045f,0.16f,0.05f,rgb(225,185,157));
    ellipsoid(fb,x+0.20f,0.57f+bob-walk*0.45f,z,0.045f,0.16f,0.05f,rgb(225,185,157));
    ellipsoid(fb,x,0.91f+bob,z,0.13f,0.15f,0.12f,rgb(225,185,157));
    ellipsoid(fb,x,1.02f+bob,z+0.015f,0.14f,0.08f,0.13f,rgb(111,77,56));
}
static void draw_family_home(uint8_t *fb){
    if(chapter_stage<10 || house_fall_progress>=1.0f)return;
    float p=house_fall_progress;
    float slide=p*p*(3.0f-2.0f*p);
    float x=4.15f+slide*2.1f+house_resist*0.025f*sinf(anim_time*18.0f), z=-2.72f+slide*0.9f;
    float y=0.15f-slide*2.2f;
    float tilt=slide*0.52f;
    /* La casa se inclina de verdad mientras resbala hacia el vacio. */
    float sx=1.0f-0.20f*slide;
    box_lean(fb,x,y,z,2.35f*sx,1.75f*sx,1.45f*sx,tilt,rgb(151,112,88));
    box_lean(fb,x,y+1.75f*sx,z,2.55f*sx,0.22f*sx,1.65f*sx,tilt,rgb(91,64,75));
    box_lean(fb,x-0.72f*sx,y+0.55f*sx,z-0.74f*sx,0.42f*sx,0.75f*sx,0.08f*sx,tilt,rgb(75,105,116));
    box_lean(fb,x+0.55f*sx,y+0.55f*sx,z-0.74f*sx,0.42f*sx,0.75f*sx,0.08f*sx,tilt,rgb(75,105,116));
    box_lean(fb,x,y+0.18f,z+0.80f,2.1f*sx,0.12f,0.12f,tilt,rgb(109,79,67));
}
static void draw_fallen_home(uint8_t *fb){
    if(house_fall_progress<1.0f)return;
    box(fb,5.75f,-1.72f,-1.82f,0.82f,0.28f,0.14f,rgb(105,91,83));
    box(fb,6.28f,-1.94f,-1.42f,0.48f,0.20f,0.12f,rgb(126,105,91));
    box(fb,5.35f,-2.05f,-1.25f,0.36f,0.14f,0.16f,rgb(91,82,79));
}
static void draw_giant_hand(uint8_t *fb){
    if(chapter_stage<10 || chapter_stage>=12)return;
    /* La mano oscila y se cierra lentamente mientras la tormenta arrecia. */
    float sway=0.19f*sinf(anim_time*1.8f);
    float reach=0.10f*sinf(anim_time*2.7f);
    float grip=0.5f+0.5f*sinf(anim_time*1.35f);
    float officer_swing=0.13f*sinf(anim_time*2.2f+0.7f);
    float ox=6.2f+sway+officer_swing;
    ellipsoid(fb,6.3f+sway*0.45f,3.8f+reach,-7.2f,0.58f,1.55f,0.58f,rgb(35,29,53));
    ellipsoid(fb,6.15f+sway,2.65f+reach,-7.0f,0.82f,0.62f,0.52f,rgb(43,34,66));
    for(int i=0;i<5;i++){
        float fx=5.55f+(float)i*0.30f;
        float curl=grip*(0.10f+(float)(i%2)*0.035f);
        float fy=2.05f+reach-curl;
        ellipsoid(fb,fx+sway+officer_swing*0.18f,fy,-7.0f,
                  0.16f,0.62f-curl*0.45f,0.17f,rgb(48,37,72));
    }
    /* El agente atrapado se balancea bajo la mano; movimiento suave, sin detalles graficos. */
    ellipsoid(fb,ox,1.10f+reach*0.35f,-6.95f,0.20f,0.28f,0.15f,rgb(63,93,133));
    ellipsoid(fb,ox+0.035f,1.48f+reach*0.35f,-6.95f,0.13f,0.14f,0.12f,rgb(218,177,148));
    ellipsoid(fb,ox-0.025f,0.78f+reach*0.35f,-6.95f,0.13f,0.22f,0.13f,rgb(39,39,51));
}
static void draw_mystery_door(uint8_t *fb){
    if(chapter_stage<16)return;
    float glow=0.05f+0.04f*sinf(anim_time*3.0f);
    box(fb,7.2f,0.0f,-8.8f,1.65f,2.8f,0.22f,rgb(70,54,75));
    box(fb,7.2f,0.12f,-8.64f,1.22f,2.48f,0.08f,rgb(32,29,48));
    box(fb,7.2f,0.18f,-8.57f,0.88f,2.18f,0.035f,rgb(91,66,113));
    ellipsoid(fb,7.68f,1.25f+glow,-8.48f,0.07f,0.07f,0.05f,rgb(238,198,117));
}
static void draw_navi(uint8_t *fb){
    if(chapter_stage<10 || chapter_stage>=11)return;
    float lunge=fmaxf(0.0f,sinf(anim_time*2.1f))*0.42f;
    float x=5.0f,z=-6.2f,bob=0.16f*sinf(anim_time*2.8f);
    float pulse=1.0f+0.07f*sinf(anim_time*5.0f);
    Color core=attack_flash>0.0f?rgb(232,118,105):rgb(49,39,75);
    /* Nevi organico: nucleo ovalado, placas suaves y apendices curvos. */
    ellipsoid(fb,x,1.02f+bob,z-lunge,0.43f*pulse,0.58f*pulse,0.38f,core);
    ellipsoid(fb,x,1.08f+bob,z-0.285f-lunge,0.25f,0.34f,0.16f,rgb(28,25,48));
    ellipsoid(fb,x,0.78f+bob,z-0.02f-lunge,0.28f,0.19f,0.27f,rgb(66,51,94));
    for(int i=0;i<5;i++){
        float a=(float)i*1.2566f+anim_time*0.72f;
        float wave=0.10f*sinf(anim_time*3.0f+(float)i);
        float ax=x+cosf(a)*(0.42f+wave);
        float ay=1.04f+bob+sinf(a)*0.46f;
        float az=z-lunge+sinf(a*1.7f)*0.12f;
        ellipsoid(fb,ax,ay,az,0.12f,0.22f,0.13f,rgb(66,51,94));
        ellipsoid(fb,ax+cosf(a)*0.10f,ay+0.15f,az,0.075f,0.14f,0.08f,rgb(82,61,111));
    }
    /* Ojos carmesi y pequenos brillos en el nucleo. */
    float blink=(sinf(anim_time*1.7f)>0.94f)?0.012f:0.045f;
    ellipsoid(fb,x-0.095f,1.12f+bob,z-0.425f-lunge,0.035f,blink,0.018f,rgb(245,85,91));
    ellipsoid(fb,x+0.095f,1.12f+bob,z-0.425f-lunge,0.035f,blink,0.018f,rgb(245,85,91));
    ellipsoid(fb,x,0.98f+bob,z-0.435f-lunge,0.035f,0.055f,0.018f,rgb(191,105,177));
}
static void draw_npcs(uint8_t *fb){
    /* Rutas cortas y cerradas por la plaza: peatones lejos de Aujean
       y de la ruta del nino de la mision. */
    float t=anim_time*0.16f;
    float a=sinf(t), b=cosf(t*0.82f+0.7f);
    float c=sinf(t*0.68f+2.0f), d=cosf(t*0.74f+1.3f);
    draw_npc(fb,-4.0f+1.15f*a,1.1f+0.35f*b,0.0f,rgb(73,105,145),rgb(91,57,48));
    draw_npc(fb,4.0f+1.05f*b,1.8f+0.30f*a,1.7f,rgb(151,83,76),rgb(220,179,91));
    draw_npc(fb,-5.8f+0.65f*c,-7.0f+0.45f*d,3.1f,rgb(87,132,104),rgb(65,49,43));
    draw_npc(fb,5.8f+0.55f*d,-7.2f+0.40f*c,4.4f,rgb(132,91,145),rgb(54,47,62));
    draw_npc(fb,2.8f+1.20f*sinf(t*0.55f+3.0f),5.0f+0.22f*cosf(t),5.2f,rgb(181,132,76),rgb(120,75,48));
    draw_sitting_npc(fb,-4.2f,-1.0f,0.6f,rgb(91,112,145),rgb(73,54,48));
    draw_sitting_npc(fb,4.3f,-1.0f,2.4f,rgb(145,88,78),rgb(210,174,96));
}
static void plaza_scene(uint8_t *fb){
    float night=night_amount();
    float flicker=0.5f+0.5f*sinf(anim_time*0.31f);
    int glow=(int)(night*(0.72f+0.28f*flicker)*150.0f);
    Color window_glow=rgb(85+glow,113+(int)(glow*0.72f),112+(int)(glow*0.30f));
    Color side_glow=rgb(76+glow,111+(int)(glow*0.70f),119+(int)(glow*0.28f));
    /* Plaza de piedra y losas visibles, con canal a un costado. */
    box(fb,0.0f,-0.12f,-1.0f,22.0f,0.22f,19.0f,rgb(157,119,88));
    for(int i=-4;i<=4;i++){
        box(fb,(float)i*2.25f,0.012f,2.0f,0.035f,0.012f,8.0f,rgb(190,151,111));
        box(fb,(float)i*2.25f,0.014f,-5.0f,0.035f,0.012f,4.0f,rgb(190,151,111));
    }
    for(int z=-7;z<=5;z+=3)
        for(int x=-8;x<=8;x+=4)
            box(fb,(float)x,0.018f,(float)z,3.7f,0.012f,0.035f,rgb(185,143,104));
    /* Canal y muelle de piedra a la izquierda. */
    box(fb,-11.35f,-0.25f,-1.0f,2.0f,0.12f,20.0f,rgb(35,62,69));
    box(fb,-10.25f,0.12f,-1.0f,0.28f,0.42f,20.0f,rgb(91,66,55));
    for(int z=-9;z<=7;z+=2)
        box(fb,-9.95f,0.62f,(float)z,0.12f,0.95f,0.12f,rgb(67,52,45));
    /* Fuente circular central con agua y obelisco de piedra. */
    ellipsoid(fb,0.0f,0.24f,-3.0f,2.55f,0.34f,2.25f,rgb(105,77,63));
    ellipsoid(fb,0.0f,0.43f,-3.0f,2.12f,0.16f,1.86f,rgb(66,111,112));
    float ripple=0.045f+0.025f*sinf(anim_time*1.8f);
    ellipsoid(fb,0.20f,0.56f+ripple,-3.0f,1.42f,0.035f,1.22f,rgb(91,145,139));
    ellipsoid(fb,-0.34f,0.57f-ripple,-3.0f,0.82f,0.022f,0.68f,rgb(112,164,151));
    box(fb,0.0f,0.55f,-3.0f,0.72f,0.30f,0.72f,rgb(143,111,83));
    box(fb,0.0f,0.85f,-3.0f,0.48f,1.85f,0.48f,rgb(181,157,126));
    box(fb,0.0f,2.68f,-3.0f,0.34f,0.55f,0.34f,rgb(194,170,139));
    box(fb,0.0f,3.22f,-3.0f,0.18f,0.55f,0.18f,rgb(205,183,148));
    /* Escalinatas curvas aproximadas alrededor de la plaza. */
    for(int i=0;i<5;i++){
        float w=5.0f+(float)i*0.65f;        box(fb,0.0f,0.04f+(float)i*0.10f,-5.8f,w,0.12f,0.48f,rgb(174,132,96));
    }
    /* Bancos, faroles y puestos de mercado. */
    bench(fb,-4.2f,-1.0f); bench(fb,4.3f,-1.0f);
    bench(fb,-3.7f,3.5f); bench(fb,4.0f,3.5f);
    lamp(fb,-5.8f,-3.0f); lamp(fb,5.8f,-3.0f);
    market_stall(fb,-7.2f,-1.8f,rgb(145,72,62));
    market_stall(fb,7.0f,-1.4f,rgb(119,69,58));
    /* Detalles animados de la plaza: toldos y banderin al viento. */
    float breeze=sinf(anim_time*1.35f)*0.075f;
    box_lean(fb,-7.2f,1.82f,-1.8f,2.55f,0.10f,1.55f,breeze,rgb(145,72,62));
    box_lean(fb,7.0f,1.82f,-1.4f,2.55f,0.10f,1.55f,-breeze*0.85f,rgb(119,69,58));
    box(fb,-5.8f,2.82f,-3.0f,0.045f,0.48f,0.045f,rgb(82,62,54));
    box_lean(fb,-5.8f,2.62f,-3.0f,0.72f,0.26f,0.08f,breeze*1.8f,rgb(190,91,72));
    /* Kiosco abovedado a la izquierda. */
    box(fb,-7.0f,0.0f,-5.2f,2.4f,1.55f,2.1f,rgb(119,83,69));
    ellipsoid(fb,-7.0f,1.72f,-5.2f,1.28f,0.92f,1.15f,rgb(111,82,81));
    ellipsoid(fb,-7.0f,2.55f,-5.2f,0.18f,0.22f,0.18f,rgb(188,157,120));
    for(int i=-1;i<=1;i++){
        box(fb,-7.0f+(float)i*0.68f,0.25f,-4.12f,0.14f,1.2f,0.14f,rgb(202,171,135));
    }
    /* Fachadas del fondo, ventanas y pasarelas elevadas. */
    for(int i=0;i<7;i++){
        float x=-9.0f+(float)i*3.0f;
        float h=5.0f+(float)((i*3)%4)*0.75f;
        box(fb,x,0.0f,-10.0f,2.75f,h,1.8f,rgb(113,91,88));
        for(int j=0;j<2;j++){
            float pulse=0.65f+0.35f*sinf(anim_time*0.19f+(float)(i*3+j)*1.7f);
            int warmth=(int)((float)glow*pulse);
            Color pane=rgb(85+warmth,113+(int)(warmth*0.72f),112+(int)(warmth*0.30f));
            box(fb,x-0.62f+(float)j*1.24f,1.8f,-8.98f,0.48f,1.05f,0.08f,pane);
        }
        box(fb,x,h,-10.0f,2.95f,0.18f,2.0f,rgb(82,65,60));
    }
    box(fb,0.0f,4.0f,-8.8f,18.0f,0.22f,0.28f,rgb(88,69,58));
    /* Barandas y postes del paseo. */
    for(int x=-8;x<=8;x+=2){
        box(fb,(float)x,0.0f,6.8f,0.12f,0.82f,0.12f,rgb(76,57,47));
    }
    box(fb,0.0f,0.78f,6.8f,17.0f,0.12f,0.12f,rgb(91,66,52));

    /* Molduras, ventanas y balcones para dar escala a Hekseville. */
    for(int i=0;i<7;i++){
        float bx=-9.0f+(float)i*3.0f;
        float bh=5.0f+(float)((i*3)%4)*0.75f;
        Color trim=(i%2)?rgb(190,157,126):rgb(174,142,120);
        box(fb,bx,0.12f,-8.94f,2.82f,0.10f,0.12f,trim);
        box(fb,bx,bh*0.56f,-8.91f,2.80f,0.08f,0.12f,trim);
        for(int row=0;row<2;row++){
            float wy=1.05f+(float)row*1.72f;
            for(int col=0;col<2;col++){
                float wx=bx-0.62f+(float)col*1.24f;
                box(fb,wx,wy,-8.90f,0.58f,0.08f,0.14f,rgb(207,174,139));
                box(fb,wx,wy+0.52f,-8.90f,0.58f,0.08f,0.14f,rgb(207,174,139));
                box(fb,wx-0.25f,wy+0.26f,-8.90f,0.07f,0.52f,0.14f,rgb(207,174,139));
                box(fb,wx+0.25f,wy+0.26f,-8.90f,0.07f,0.52f,0.14f,rgb(207,174,139));
            }
        }
        box(fb,bx,3.15f,-8.72f,2.25f,0.10f,0.48f,rgb(105,75,65));
        for(int post=-2;post<=2;post++)
            box(fb,bx+(float)post*0.48f,3.36f,-8.54f,0.055f,0.34f,0.055f,rgb(190,157,126));
    }

    /* Pasarela elevada y pilares laterales de piedra. */
    box(fb,-9.35f,3.45f,-2.0f,0.42f,6.9f,0.62f,rgb(117,91,83));
    box(fb,9.35f,3.45f,-2.0f,0.42f,6.9f,0.62f,rgb(117,91,83));
    box(fb,0.0f,6.75f,-2.0f,18.8f,0.34f,0.62f,rgb(133,101,88));
    box(fb,0.0f,6.95f,-2.0f,18.2f,0.08f,0.72f,rgb(190,151,111));

    /* Volumen urbano lateral: fachadas escalonadas para enmarcar la plaza
       sin cerrar el campo de vision ni tapar a Kat. */
    for(int side=-1;side<=1;side+=2){
        for(int i=0;i<3;i++){
            float x=(float)side*(8.8f+(float)i*1.15f);
            float z=3.8f-(float)i*4.1f;
            float h=4.4f+(float)((i+1)%3)*1.15f;
            Color wall=(i%2)?rgb(139,104,91):rgb(158,119,96);
            Color trim=(i%2)?rgb(210,174,137):rgb(218,187,151);
            box(fb,x,h*0.5f,z,2.0f,h,1.65f,wall);
            box(fb,x,h+0.06f,z,2.18f,0.16f,1.78f,trim);
            for(int row=0;row<2;row++){
                float wy=1.25f+(float)row*1.55f;
                box(fb,x-0.48f,wy,z-0.84f,0.48f,0.78f,0.06f,side_glow);
                box(fb,x+0.48f,wy,z-0.84f,0.48f,0.78f,0.06f,side_glow);
                box(fb,x,wy+0.43f,z-0.90f,1.22f,0.10f,0.18f,trim);
                box(fb,x,wy-0.43f,z-0.90f,1.22f,0.10f,0.18f,trim);
            }
            box(fb,x,0.24f,z-0.92f,2.12f,0.18f,0.16f,rgb(91,66,57));
        }
    }
    /* Faroles colgantes y banderines para romper las masas lisas. */
    for(int i=0;i<4;i++){
        float x=-5.4f+(float)i*3.6f;
        box(fb,x,4.15f,-6.2f,0.07f,0.9f,0.07f,rgb(73,58,57));
        ellipsoid(fb,x,3.68f,-6.2f,0.16f,0.20f,0.16f,rgb(245,202,133));
    }

    /* Reflejos del canal: geometria minima, sin efectos costosos. */
    for(int z=-8;z<=6;z+=2){
        box(fb,-11.25f,-0.175f,(float)z,1.10f,0.018f,0.055f,rgb(92,151,153));
        box(fb,-10.92f,-0.165f,(float)z+0.55f,0.42f,0.014f,0.035f,rgb(135,174,164));
    }
}

static void wake_scene(uint8_t *fb){
    /* Basurero de Hekseville: suelo irregular, muros de contencion y chatarra acumulada. */
    box(fb,0.0f,-0.22f,-1.0f,17.0f,0.30f,19.0f,rgb(65,65,69));
    box(fb,-7.8f,0.0f,-2.0f,0.85f,5.2f,19.0f,rgb(79,75,78));
    box(fb,7.8f,0.0f,-2.0f,0.85f,5.2f,19.0f,rgb(84,77,78));
    box(fb,0.0f,4.7f,-8.8f,16.0f,0.42f,0.9f,rgb(72,67,73));
    /* Montones de escombros al fondo: hormigon, madera y metal oxidado. */
    ellipsoid(fb,-5.2f,0.38f,-5.2f,1.25f,0.62f,1.05f,rgb(91,84,79));
    ellipsoid(fb,-4.3f,0.42f,-5.5f,0.90f,0.55f,0.82f,rgb(111,91,76));
    box_lean(fb,-5.0f,0.35f,-4.4f,1.8f,0.18f,0.38f,-0.24f,rgb(117,79,57));
    box_lean(fb,-3.7f,0.25f,-5.0f,1.4f,0.16f,0.30f,0.38f,rgb(75,91,94));
    ellipsoid(fb,5.0f,0.38f,-6.2f,1.55f,0.65f,1.0f,rgb(83,80,77));
    ellipsoid(fb,4.1f,0.28f,-5.5f,0.85f,0.40f,0.70f,rgb(112,91,72));
    box_lean(fb,5.4f,0.18f,-4.8f,1.7f,0.16f,0.32f,-0.34f,rgb(91,103,101));
    /* Contenedor volcado y su tapa abollada. */
    box(fb,-5.8f,0.0f,-1.6f,2.0f,1.35f,1.35f,rgb(65,88,83));
    box(fb,-5.8f,1.34f,-1.6f,2.12f,0.12f,1.43f,rgb(48,66,65));
    box(fb,-6.78f,0.20f,-0.88f,0.10f,0.75f,0.08f,rgb(137,111,83));
    /* Sacos de basura reconocibles, agrupados junto al contenedor. */
    ellipsoid(fb,-4.0f,0.34f,-1.7f,0.43f,0.42f,0.40f,rgb(48,53,57));
    ellipsoid(fb,-3.55f,0.30f,-1.95f,0.38f,0.34f,0.36f,rgb(61,62,64));
    ellipsoid(fb,3.7f,0.34f,-3.5f,0.48f,0.43f,0.42f,rgb(48,53,57));
    ellipsoid(fb,4.25f,0.27f,-3.25f,0.38f,0.32f,0.34f,rgb(66,62,58));
    ellipsoid(fb,5.0f,0.28f,-2.8f,0.34f,0.30f,0.32f,rgb(52,58,57));
    /* Neumaticos, tubos y planchas rotas para romper la silueta limpia del lugar. */
    ellipsoid(fb,5.8f,0.22f,-1.0f,0.52f,0.22f,0.52f,rgb(38,39,42));
    ellipsoid(fb,5.8f,0.24f,-1.0f,0.27f,0.24f,0.27f,rgb(83,78,72));
    box_lean(fb,2.9f,0.12f,-5.0f,2.0f,0.10f,0.48f,0.20f,rgb(104,91,75));
    box_lean(fb,2.2f,0.18f,-4.65f,1.2f,0.12f,0.24f,-0.48f,rgb(76,91,94));
    box(fb,-1.9f,0.10f,-4.0f,0.18f,0.22f,1.35f,rgb(119,91,65));
    box(fb,-1.65f,0.10f,-3.8f,0.16f,0.16f,1.05f,rgb(87,100,99));
    /* Charcos oscuros y residuos pequeños alrededor de Kat. */
    ellipsoid(fb,3.0f,0.012f,-1.7f,0.90f,0.018f,0.48f,rgb(48,62,61));
    ellipsoid(fb,-2.4f,0.014f,2.0f,0.72f,0.018f,0.36f,rgb(55,65,62));
    box(fb,-1.8f,0.025f,1.8f,0.9f,0.035f,0.55f,rgb(151,128,99));
    box(fb,2.0f,0.03f,2.5f,0.65f,0.04f,0.42f,rgb(105,105,99));
    box(fb,4.8f,0.025f,0.8f,0.75f,0.035f,0.50f,rgb(137,116,91));
    /* Detalles de silueta: cables, placas dobladas y reflejos en metal mojado. */
    box_lean(fb,-6.9f,1.05f,1.2f,0.10f,2.1f,0.12f,-0.12f,rgb(120,105,91));
    box_lean(fb,6.65f,0.55f,2.0f,1.35f,0.10f,0.48f,0.16f,rgb(119,128,124));
    ellipsoid(fb,-5.75f,0.035f,3.1f,0.72f,0.022f,0.30f,rgb(76,82,78));
    ellipsoid(fb,5.25f,0.038f,3.6f,0.55f,0.020f,0.24f,rgb(82,86,80));
    /* Escalinata de Hekseville inspirada en su arquitectura del juego original:
       piedra envejecida, terrazas, barandas ornamentales y faroles calidos. */
    box(fb,-2.02f,0.78f,-6.42f,0.28f,1.08f,4.70f,rgb(111,91,82));
    box(fb, 2.02f,0.78f,-6.42f,0.28f,1.08f,4.70f,rgb(111,91,82));
    /* Zocalos y molduras de piedra en los laterales. */
    box(fb,-1.82f,0.28f,-6.40f,0.09f,0.12f,4.58f,rgb(157,130,105));
    box(fb, 1.82f,0.28f,-6.40f,0.09f,0.12f,4.58f,rgb(157,130,105));
    for(int step=0;step<10;step++){
        float z=-4.48f-(float)step*0.405f;
        float y=0.105f+(float)step*0.205f;
        Color tread=(step%2)?rgb(139,119,105):rgb(153,130,111);
        box(fb,0.0f,y,z,1.76f,0.14f,0.245f,tread);
        box(fb,0.0f,y-0.075f,z+0.105f,1.76f,0.055f,0.035f,rgb(91,76,69));
        /* Borde claro gastado, como piedra pulida por el paso. */
        box(fb,0.0f,y+0.071f,z-0.112f,1.64f,0.018f,0.025f,rgb(184,157,127));
    }
    /* Descansillo y plataforma superior conectada a la ciudad. */
    box(fb,0.0f,2.12f,-8.62f,2.55f,0.20f,0.92f,rgb(145,122,105));
    box(fb,0.0f,2.235f,-8.62f,2.46f,0.035f,0.86f,rgb(169,145,122));
    /* Barandas de hierro oscuro con postes de piedra en los extremos. */
    for(int rail=0;rail<2;rail++){
        float x=rail?1.18f:-1.18f;
        for(int post=0;post<6;post++){
            float z=-4.55f-(float)post*0.72f;
            float y=0.48f+(float)post*0.34f;
            box(fb,x,y,z,0.065f,0.43f,0.065f,rgb(65,62,60));
            box(fb,x,y+0.23f,z,0.13f,0.055f,0.13f,rgb(151,126,103));
        }
        box_lean(fb,x,1.22f,-6.38f,0.045f,0.045f,2.18f,0.0f,rgb(79,72,67));
        box(fb,x,0.34f,-4.55f,0.22f,0.34f,0.22f,rgb(137,111,91));
        box(fb,x,2.16f,-8.15f,0.22f,0.34f,0.22f,rgb(137,111,91));
    }
    /* Faroles clasicos de Hekseville en la entrada, luz ambar. */
    for(int lamp=0;lamp<2;lamp++){
        float x=lamp?1.72f:-1.72f;
        box(fb,x,2.48f,-8.10f,0.055f,0.55f,0.055f,rgb(58,55,54));
        box(fb,x,2.78f,-8.10f,0.20f,0.16f,0.16f,rgb(221,174,91));
        box(fb,x,2.91f,-8.10f,0.25f,0.045f,0.20f,rgb(66,61,57));
    }
    /* Arco de mamposteria sencillo: sin marquesina ni letreros modernos. */
    box(fb,0.0f,3.04f,-8.98f,2.35f,0.18f,0.32f,rgb(118,94,81));
    box(fb,-1.12f,2.70f,-8.98f,0.16f,0.52f,0.30f,rgb(118,94,81));
    box(fb, 1.12f,2.70f,-8.98f,0.16f,0.52f,0.30f,rgb(118,94,81));
    /* Pequeños bloques decorativos en el arco. */
    for(int ornament=0;ornament<5;ornament++){
        float x=-0.80f+(float)ornament*0.40f;
        box(fb,x,3.17f,-8.78f,0.12f,0.055f,0.055f,rgb(174,142,112));
    }
    /* Kat y Dusty estaticos solo durante la cinematica; en juego se dibujan sus modelos animados. */
    if(cinematic){
    /* Kat sigue siendo la misma: solo cambia el escenario del despertar. */
    float rise=fminf(1.0f,(float)cinematic_frame/190.0f); rise=rise*rise*(3.0f-2.0f*rise);
    /* Kat pasa gradualmente de estar tendida a incorporarse al despertar. */
    float bodyY=0.20f+rise*0.42f;
    float torsoRise=rise*0.30f;
    ellipsoid(fb,-0.65f,bodyY+torsoRise,1.20f,
              0.28f,0.16f+rise*0.12f,0.62f-rise*0.20f,rgb(38,31,49));
    /* Brazos apoyados en el suelo al principio; se levantan con el torso. */
    ellipsoid(fb,-0.91f,bodyY-0.02f+rise*0.23f,1.02f-rise*0.10f,
              0.09f,0.10f,0.43f,rgb(38,31,49));
    ellipsoid(fb,-0.39f,bodyY-0.02f+rise*0.23f,1.02f-rise*0.10f,
              0.09f,0.10f,0.43f,rgb(38,31,49));
    float headY=bodyY+0.04f+rise*0.35f;
    float headZ=0.72f+rise*0.16f;
    ellipsoid(fb,-0.65f,headY,headZ,0.19f,0.19f,0.19f,rgb(237,190,160));
    /* Rostro visible tambien en la toma del despertar: ojos mirando hacia Dusty. */
    ellipsoid(fb,-0.715f,headY+0.025f,headZ-0.178f,0.022f,0.034f,0.012f,rgb(183,43,72));
    ellipsoid(fb,-0.585f,headY+0.025f,headZ-0.178f,0.022f,0.034f,0.012f,rgb(183,43,72));
    ellipsoid(fb,-0.65f,headY-0.055f,headZ-0.187f,0.022f,0.009f,0.008f,rgb(137,65,78));
    ellipsoid(fb,-0.80f,headY+0.16f,headZ+0.055f,0.19f,0.08f,0.19f,rgb(230,177,73));
    ellipsoid(fb,-0.85f,bodyY-0.08f+rise*0.10f,1.65f-rise*0.20f,
              0.10f,0.09f,0.42f,rgb(230,177,73));
    float approach=fminf(1.0f,(float)cinematic_frame/250.0f);
    float catX=2.5f-1.7f*approach, catZ=0.25f+0.45f*approach;
    float catBob=0.06f*sinf((float)cinematic_frame*0.06f);
    ellipsoid(fb,catX,0.48f+catBob,catZ,0.28f,0.18f,0.25f,rgb(39,34,59));
    ellipsoid(fb,catX,0.68f+catBob,catZ-0.06f,0.17f,0.16f,0.16f,rgb(55,48,78));
    ellipsoid(fb,catX-0.12f,0.86f+catBob,catZ-0.07f,0.06f,0.17f,0.06f,rgb(47,39,68));
    ellipsoid(fb,catX+0.12f,0.86f+catBob,catZ-0.07f,0.06f,0.17f,0.06f,rgb(47,39,68));
    ellipsoid(fb,catX+0.27f,0.50f+catBob,catZ+0.20f,0.22f,0.055f,0.06f,rgb(54,45,76));
    /* Dusty comienza a emitir luz cuando se acerca a Kat. */
    if(cinematic_frame>175){
        float glow=0.5f+0.5f*sinf((float)cinematic_frame*0.075f);
        Color aura=rgb(45+(int)(22*glow),48+(int)(30*glow),76+(int)(48*glow));
        ellipsoid(fb,catX,0.60f+catBob,catZ,0.43f+0.08f*glow,0.30f+0.05f*glow,0.40f,aura);
        /* Cuatro destellos ligeros: movimiento legible con menos coste que seis mallas. */
        for(int i=0;i<4;i++){
            float a=(float)i*1.5708f+(float)cinematic_frame*0.025f;
            float rr=0.50f+0.07f*sinf((float)cinematic_frame*0.04f+i);
            box(fb,catX+cosf(a)*rr,0.72f+catBob+sinf(a)*0.34f,catZ+sinf(a)*rr,
                0.055f,0.055f,0.055f,rgb(151,205,239));
        }
    }
    } else if(opening_stage==2 && chapter_stage<=2){
        /* Dusty permanece visible al tomar el control; espera junto a Kat y
           conserva un pequeño movimiento de respiracion/cola. */
        float bob=0.035f*sinf(anim_time*2.8f);
        float catX=1.15f, catZ=0.55f;
        ellipsoid(fb,catX,0.43f+bob,catZ,0.28f,0.18f,0.25f,rgb(39,34,59));
        ellipsoid(fb,catX,0.63f+bob,catZ-0.06f,0.17f,0.16f,0.16f,rgb(55,48,78));
        ellipsoid(fb,catX-0.12f,0.81f+bob,catZ-0.07f,0.06f,0.17f,0.06f,rgb(47,39,68));
        ellipsoid(fb,catX+0.12f,0.81f+bob,catZ-0.07f,0.06f,0.17f,0.06f,rgb(47,39,68));
        ellipsoid(fb,catX+0.27f,0.45f+bob,catZ+0.20f,0.22f,0.055f,0.06f,rgb(54,45,76));
        float glow=0.5f+0.5f*sinf(anim_time*1.7f);
        ellipsoid(fb,catX,0.55f+bob,catZ,0.34f+0.035f*glow,0.23f,0.31f,
                  rgb(43+(int)(9*glow),47+(int)(15*glow),69+(int)(25*glow)));
    }
}
static void scene(uint8_t *fb,float eye){
    if(!fb)return;
    stereo_eye=eye;
    memset(fb,0,W*H*3);
    /* 0x7f llena cada profundidad con FLT_MAX sin un bucle de 96.000 escrituras. */
    memset(depthbuf,0x7f,sizeof(depthbuf));
    /* Cielo por filas: calcular el color una sola vez por linea, no por pixel. */
    for(int y=0;y<H;y++){
        float horizon=1.0f-(float)y/(float)H;
        int storm=(!cinematic && chapter_stage>=10);
        int wake_dump=(cinematic && opening_stage==1);
        uint8_t r=(uint8_t)(wake_dump?112.0f+24.0f*horizon:(cinematic?190.0f+35.0f*horizon:(storm?62.0f+15.0f*horizon:150.0f+20.0f*horizon)));
        uint8_t g=(uint8_t)(wake_dump?105.0f+22.0f*horizon:(cinematic?112.0f+42.0f*horizon:(storm?68.0f+17.0f*horizon:105.0f+24.0f*horizon)));
        uint8_t b=(uint8_t)(wake_dump?101.0f+20.0f*horizon:(cinematic?91.0f+48.0f*horizon:(storm?91.0f+24.0f*horizon:65.0f+30.0f*horizon)));
        for(int x=0;x<W;x++){
            int i=(x*H+(H-1-y))*3;
            fb[i]=b; fb[i+1]=g; fb[i+2]=r;
        }
    }
    /* Sol y nubes solo en exteriores: ahorra rasterizado en el basurero. */
    if(!(cinematic && opening_stage==1) && !(opening_stage==2 && !dumpster_exit)){
        float night=night_amount();
        Color sun_color=rgb(246-(int)(night*85.0f),190-(int)(night*70.0f),132+(int)(night*38.0f));
        ellipsoid(fb,5.8f,8.0f,-18.0f,2.4f,2.4f,0.35f,sun_color);
        for(int c=0;c<5;c++){
            float drift=cinematic?sinf((float)cinematic_frame*0.008f+c)*0.45f:sinf(anim_time*0.018f+(float)c*0.9f)*0.72f;
            float cx=-10.0f+(float)c*5.0f+drift;
            ellipsoid(fb,cx,5.0f+(float)(c%2)*1.2f,-13.0f,2.4f,0.35f,0.65f,rgb(218,190,184));
            ellipsoid(fb,cx+1.3f,5.15f+(float)(c%2)*1.2f,-13.1f,1.8f,0.28f,0.58f,rgb(226,199,190));
        }
    }
    /* Silueta lejana solo en exteriores: en el basurero queda oculta y no se rasteriza. */
    if(!(cinematic && opening_stage==1) && !(opening_stage==2 && !dumpster_exit)){
    for(int i=0;i<11;i++){
        float bx=-17.0f+(float)i*3.4f;
        float bh=3.0f+(float)((i*7)%5)*1.35f;
        box(fb,bx,0.0f,-15.5f,2.5f,bh,2.0f,rgb(120,105,135));
        box(fb,bx, bh,-15.5f,0.35f,0.8f,0.35f,rgb(185,151,132));
    }
    }
    if(cinematic && opening_stage==0){
        /* Plataforma flotante bajo la manzana, vista durante la caida. */
        box(fb,-0.25f,-0.12f,1.2f,3.2f,0.18f,2.8f,rgb(102,91,120));
        /* Fruto suave y redondeado con giro continuo durante la caida. */
        draw_opening_apple(fb,apple_y,cinematic_frame);
        /* Particulas doradas que acompañan la caida. */
        for(int i=0;i<14;i++){
            float a=(float)i*0.449f+(float)cinematic_frame*0.025f;
            float r=0.72f+0.16f*sinf((float)cinematic_frame*0.04f+(float)i);
            float sx=-0.25f+cosf(a)*r;
            float sy=apple_y+sinf(a)*r;
            float sz=1.2f+sinf(a*1.7f)*0.52f;
            box(fb,sx,sy,sz,0.045f,0.045f,0.045f,rgb(255,218,151));
        }
    }
    if(cinematic && opening_stage==0){
        /* Silueta simple de la ciudad durante la cinematica de la manzana. */
        box(fb,0,-0.45f,0,24,0.7f,24,rgb(83,91,111));
        for(int i=-3;i<=3;i++){
            box(fb,(float)i*4,0.0f,-8,2.8f,4.5f,2.8f,rgb(111,119,143));
            box(fb,(float)i*4+1.1f,4.5f,-8,0.45f,0.25f,0.45f,rgb(211,180,111));
        }
        box(fb,-7,0,-2,3,6,3,rgb(120,106,137));
        box(fb,7,0,-4,3,7,3,rgb(104,119,146));
        box(fb,-10,0,5,3,3,3,rgb(132,116,142));
    } else if(cinematic && opening_stage==1){
        wake_scene(fb);
    } else if(opening_stage==2 && !dumpster_exit){
        /* El basurero permanece activo hasta cruzar realmente las escaleras.
           No dependemos del numero de dialogo/etapa para cambiar de escenario. */
        wake_scene(fb);
    } else {
        plaza_scene(fb);
        draw_npcs(fb);
        draw_family_home(fb);
        draw_fallen_home(fb);
        draw_giant_hand(fb);
        draw_mystery_door(fb);
        if(chapter_stage<16)draw_old_man(fb);
        if(chapter_stage>=12)draw_child(fb);
        draw_navi(fb);
    }
    if(!cinematic){
    if(shadows_enabled && !cinematic){
        /* Sombra eliptica simple bajo Kat: barata y sin luces dinamicas. */
        ellipsoid(fb,px,0.028f,pz,0.30f,0.018f,0.20f,rgb(53,44,58));
    }
    if(landing_dust>0.08f){
        for(int k=0;k<6;k++){
            float a=(float)k*1.047198f+anim_time*1.8f;
            float r=0.22f+(1.0f-landing_dust)*0.42f;
            ellipsoid(fb,px+cosf(a)*r,0.055f+(1.0f-landing_dust)*0.16f,pz+sinf(a)*r,
                      0.045f*landing_dust,0.025f*landing_dust,0.045f*landing_dust,rgb(206,177,190));
        }
    }
    /* Gemas rosadas: halo suave, cuerpo facetado, nucleo y destellos. */
    for(int i=0;i<3;i++)if(!crystals[i]){
        float sx=-3.0f+(float)i*3.0f;
        float phase=anim_time*2.0f+(float)i*1.7f;
        float bob=0.18f*sinf(phase);
        float pulse=0.5f+0.5f*sinf(phase*1.35f);
        ellipsoid(fb,sx,1.15f+bob,-4.8f,0.31f+0.035f*pulse,0.39f,0.31f,
                  rgb(111+(int)(25*pulse),43+(int)(22*pulse),82+(int)(25*pulse)));
        ellipsoid(fb,sx,1.15f+bob,-4.8f,0.19f,0.31f,0.19f,rgb(239,105,174));
        ellipsoid(fb,sx-0.035f,1.19f+bob,-4.91f,0.075f,0.21f,0.075f,rgb(255,224,244));
        for(int k=0;k<4;k++){float a=phase+(float)k*1.570796f;ellipsoid(fb,sx+cosf(a)*0.38f,1.15f+bob+sinf(a)*0.43f,-4.8f,0.035f,0.045f,0.035f,rgb(255,198,231));}
    }
    /* Kat: modelo low-poly mas definido, inspirado en su atuendo original.
       El pelo y la bufanda reaccionan al movimiento para dar silueta dinamica. */
    float x=px, z=pz;
    float gait=anim_time*10.0f;
    float air=fminf(1.0f,player_y/2.0f);
    float momentum=sqrtf(vx*vx+vy*vy+vz*vz);
    float flight_pose=fmaxf(air,(chapter_stage>=8 && gravity)?fminf(1.0f,0.25f+momentum*18.0f):0.0f);
    /* La postura cambia segun el flujo lateral y la velocidad real de Kat. */
    float lateral_flow=(vx*cosf(yaw)-vz*sinf(yaw));
    float forward_flow=sqrtf(vx*vx+vz*vz);
    float flight_spread=flight_pose*(0.10f+fminf(0.12f,forward_flow*3.0f));
    float legA=sinf(gait)*0.22f*move_amount*(1.0f-flight_pose)+flight_spread+lateral_flow*1.8f*flight_pose;
    float legB=-sinf(gait)*0.22f*move_amount*(1.0f-flight_pose)+flight_spread-lateral_flow*1.8f*flight_pose;
    float liftA=fmaxf(0.0f,cosf(gait))*0.11f*move_amount*(1.0f-flight_pose)+0.08f*flight_pose;
    float liftB=fmaxf(0.0f,-cosf(gait))*0.11f*move_amount*(1.0f-flight_pose)+0.08f*flight_pose;
    float armA=-legA*0.72f-(gravity?0.30f:0.16f)*flight_pose-lateral_flow*2.2f*flight_pose;
    float armB=-legB*0.72f-(gravity?0.30f:0.16f)*flight_pose+lateral_flow*2.2f*flight_pose;
    /* Gestos suaves: Kat acompana sus expresiones con el cuerpo. */
    float idle_gesture=sinf(anim_time*1.7f)*0.018f* (1.0f-fmaxf(move_amount,flight_pose));
    armA+=idle_gesture;
    armB-=idle_gesture*0.75f;
    if(dialogue && opening_stage==2 && chapter_stage==1){
        /* Al conocer a Dusty, levanta un poco una mano y responde con curiosidad. */
        float curious_wave=0.5f+0.5f*sinf(anim_time*2.0f);
        armA-=0.12f+0.045f*curious_wave;
        armB+=0.045f*curious_wave;
    }else if(dialogue && opening_stage==2 && chapter_stage>=2 && chapter_stage<=3){
        /* Mientras escucha las indicaciones, mantiene una postura atenta. */
        float attentive=0.5f+0.5f*sinf(anim_time*1.35f);
        armA-=0.035f+0.025f*attentive;
        armB-=0.020f;
    }
    float idle_factor=1.0f-fmaxf(move_amount,flight_pose);
    float idle_breath=0.018f*sinf(anim_time*1.55f)*idle_factor;
    float idle_sway=0.035f*sinf(anim_time*1.1f)*idle_factor;
    float bob=(0.5f-0.5f*cosf(gait*2.0f))*0.055f*move_amount+0.035f*flight_pose+idle_breath;
    float ky=player_y+bob-landing_pose*0.12f;
    float wind=wind_enabled?(sinf(anim_time*2.2f)*0.12f+fminf(0.16f,momentum*2.4f)+idle_sway):0.0f;
    /* Pelo y bufanda reciben mas arrastre al acelerar; el vaiven lateral
       acompana los cambios de direccion sin alterar la silueta de Kat. */
    float hair_sway=wind_enabled?(sinf(anim_time*2.8f+momentum*2.0f)*0.045f+wind*0.32f+lateral_flow*1.4f*flight_pose):0.0f;
    float scarf_flutter=wind_enabled?(sinf(anim_time*4.1f+momentum*3.0f)*0.035f+wind*0.48f+forward_flow*1.6f*flight_pose):0.0f;
    Color hair=rgb(230,177,73), hairlight=rgb(250,211,125);
    Color suit=rgb(37,31,48), suitlight=rgb(68,48,65);
    Color red=rgb(170,38,58), gold=rgb(208,157,75);
    /* Piernas, botas altas y detalles dorados. */
    kat_ellipsoid(fb,x-0.145f,ky+0.30f+liftA,z+legA,0.095f,0.29f,0.105f,rgb(42,35,48));
    kat_ellipsoid(fb,x+0.145f,ky+0.30f+liftB,z+legB,0.095f,0.29f,0.105f,rgb(42,35,48));
    kat_box(fb,x-0.145f,ky+0.045f+liftA,z-0.025f+legA,0.19f,0.12f,0.27f,suit);
    kat_box(fb,x+0.145f,ky+0.045f+liftB,z-0.025f+legB,0.19f,0.12f,0.27f,suit);
    kat_box(fb,x-0.145f,ky+0.39f+liftA,z-0.015f+legA,0.19f,0.055f,0.22f,gold);
    kat_box(fb,x+0.145f,ky+0.39f+liftB,z-0.015f+legB,0.19f,0.055f,0.22f,gold);
    /* Cadera, traje negro ajustado, panel frontal y cinturones. */
    kat_ellipsoid(fb,x,ky+0.58f,z,0.265f,0.22f,0.19f,suit);
    kat_ellipsoid(fb,x,ky+0.70f,z-0.015f,0.245f,0.105f,0.205f,red);
    kat_ellipsoid(fb,x,ky+0.77f,z-0.02f,0.255f,0.055f,0.215f,gold);
    kat_ellipsoid(fb,x,ky+0.91f,z,0.215f,0.28f,0.18f,suit);
    kat_ellipsoid(fb,x,ky+0.91f,z-0.15f,0.13f,0.19f,0.055f,suitlight);
    kat_ellipsoid(fb,x,ky+0.84f,z-0.205f,0.07f,0.045f,0.025f,gold);
    /* Hombros, brazos y guantes oscuros con brazaletes. */
    kat_ellipsoid(fb,x-0.29f,ky+0.94f,z+armA*0.45f,0.095f,0.13f,0.11f,red);
    kat_ellipsoid(fb,x+0.29f,ky+0.94f,z+armB*0.45f,0.095f,0.13f,0.11f,red);
    kat_ellipsoid(fb,x-0.34f,ky+0.72f,z+armA,0.085f,0.25f,0.09f,rgb(224,177,145));
    kat_ellipsoid(fb,x+0.34f,ky+0.72f,z+armB,0.085f,0.25f,0.09f,rgb(224,177,145));
    kat_ellipsoid(fb,x-0.35f,ky+0.49f,z+armA*1.35f,0.095f,0.11f,0.10f,suit);
    kat_ellipsoid(fb,x+0.35f,ky+0.49f,z+armB*1.35f,0.095f,0.11f,0.10f,suit);
    kat_box(fb,x-0.35f,ky+0.58f,z+armA*1.35f,0.19f,0.045f,0.18f,gold);
    kat_box(fb,x+0.35f,ky+0.58f,z+armB*1.35f,0.19f,0.045f,0.18f,gold);
    /* Cuello alto y bufanda negra flotando hacia atras. */
    kat_ellipsoid(fb,x,ky+1.14f,z,0.10f,0.13f,0.10f,rgb(222,171,143));
    kat_box(fb,x,ky+1.10f,z+0.11f,0.34f,0.13f,0.25f,rgb(27,25,39));
    kat_ellipsoid(fb,x-0.22f-wind,ky+1.06f+scarf_flutter,z+0.43f,0.22f,0.07f,0.48f,rgb(29,26,43));
    kat_ellipsoid(fb,x+0.10f-wind*1.3f,ky+1.00f-scarf_flutter*0.7f,z+0.62f+hair_sway,0.15f,0.055f,0.42f,rgb(43,34,52));
    /* Rostro, ojos rojos, flequillo y melena larga rubia. */
    kat_ellipsoid(fb,x,ky+1.39f,z,0.205f,0.255f,0.185f,rgb(241,198,174));
    /* El flequillo queda elevado y hacia atras para no tapar los ojos. */
    kat_ellipsoid(fb,x,ky+1.58f,z+0.105f,0.235f,0.145f,0.145f,hair);
    kat_ellipsoid(fb,x-0.17f,ky+1.35f,z+0.035f,0.065f,0.34f,0.095f,hair);
    kat_ellipsoid(fb,x+0.17f,ky+1.35f,z+0.035f,0.065f,0.34f,0.095f,hair);
    kat_ellipsoid(fb,x-0.12f,ky+1.65f,z-0.045f,0.11f,0.13f,0.12f,hairlight);
    kat_ellipsoid(fb,x+0.08f,ky+1.64f,z-0.055f,0.11f,0.13f,0.12f,hairlight);
    /* Mechones traseros largos, separados para que se lean como cabello. */
    kat_ellipsoid(fb,x-0.24f-wind,ky+1.18f+hair_sway*0.55f,z+0.29f+hair_sway,0.10f,0.14f,0.60f,hair);
    kat_ellipsoid(fb,x+0.22f-wind,ky+1.16f-hair_sway*0.45f,z+0.31f-hair_sway*0.65f,0.10f,0.13f,0.57f,hair);
    kat_ellipsoid(fb,x-0.12f-wind*1.4f,ky+1.06f+hair_sway,z+0.70f+hair_sway*1.35f,0.085f,0.10f,0.53f,hairlight);
    /* Diadema oscura y ojos visibles en la cara frontal (-Z). */
    kat_ellipsoid(fb,x,ky+1.70f,z-0.015f,0.20f,0.045f,0.13f,rgb(35,29,43));
    /* Sistema reutilizable de expresiones: el rostro responde al contexto. */
    float look_x=0.0f, eye_h=0.060f, mouth_h=0.010f, mouth_w=0.040f;
    float brow_y=1.462f, brow_h=0.014f, brow_tilt=0.0f;
    bool surprised=false, worried=false, happy=false;
    if(dialogue && opening_stage==2){
        if(chapter_stage==1){ /* Primer encuentro con Dusty. */
            look_x=0.025f; eye_h=0.064f;
            if(line==26){surprised=true;eye_h=0.075f;mouth_h=0.024f;mouth_w=0.030f;}
            else if(line==27){look_x=0.035f;eye_h=0.057f;mouth_h=0.012f;}
        }else if(line==6 || line==8 || line==20){ /* Escucha una mala noticia. */
            worried=true; eye_h=0.052f; brow_y=1.451f; brow_tilt=0.025f; mouth_h=0.008f;
        }else if(line==7 || line==14 || line==16){ /* Responde con confianza/alivio. */
            happy=true; eye_h=0.055f; mouth_h=0.016f; mouth_w=0.050f;
        }else if(line==18 || line==21 || line==23){ /* Peligro o incertidumbre. */
            worried=true; eye_h=0.050f; brow_y=1.450f; brow_tilt=-0.018f; mouth_h=0.014f;
        }else{
            eye_h=0.060f; mouth_h=0.012f;
        }
    }else if(chapter_stage==1){
        look_x=0.018f;
    }else if(move_amount>0.18f){
        /* Al caminar, Kat mira al frente con una expresion concentrada. */
        eye_h=0.054f; brow_y=1.458f;
    }else if(idle_factor>0.72f){
        /* Cuando espera, Kat mira alrededor con pequenos movimientos de ojos. */
        look_x=0.018f*sinf(anim_time*0.52f);
    }
    if(surprised){brow_y=1.478f;brow_h=0.018f;}
    if(happy){brow_y=1.466f;brow_h=0.010f;}
    if(worried){brow_h=0.016f;}
    float blink_phase=fmodf(anim_time+0.35f,5.4f);
    bool kat_blink=(idle_factor>0.30f && blink_phase<0.13f) ||
                   (dialogue && fmodf(anim_time+0.8f,3.8f)<0.10f);
    if(!kat_blink){
        kat_ellipsoid(fb,x-0.075f,ky+1.405f,z-0.181f,0.043f,eye_h,0.018f,rgb(255,239,230));
        kat_ellipsoid(fb,x+0.075f,ky+1.405f,z-0.181f,0.043f,eye_h,0.018f,rgb(255,239,230));
        kat_ellipsoid(fb,x-0.075f+look_x,ky+1.400f,z-0.194f,0.026f,eye_h*0.76f,0.012f,rgb(183,43,72));
        kat_ellipsoid(fb,x+0.075f+look_x,ky+1.400f,z-0.194f,0.026f,eye_h*0.76f,0.012f,rgb(183,43,72));
        kat_ellipsoid(fb,x-0.075f+look_x,ky+1.397f,z-0.203f,0.013f,eye_h*0.56f,0.010f,rgb(48,31,43));
        kat_ellipsoid(fb,x+0.075f+look_x,ky+1.397f,z-0.203f,0.013f,eye_h*0.56f,0.010f,rgb(48,31,43));
        kat_ellipsoid(fb,x-0.086f+look_x,ky+1.427f,z-0.211f,0.010f,0.014f,0.008f,rgb(255,255,245));
        kat_ellipsoid(fb,x+0.064f+look_x,ky+1.427f,z-0.211f,0.010f,0.014f,0.008f,rgb(255,255,245));
    }else{
        kat_box(fb,x,ky+1.402f,z-0.228f,0.205f,0.018f,0.025f,rgb(91,57,58));
    }
    /* Cejas con inclinacion segun la emocion. */
    box_lean(fb,x-0.078f,ky+brow_y,z-0.205f,0.078f,brow_h,0.012f,brow_tilt,rgb(91,57,58));
    box_lean(fb,x+0.078f,ky+brow_y,z-0.205f,0.078f,brow_h,0.012f,-brow_tilt,rgb(91,57,58));
    kat_box(fb,x-0.075f,ky+1.452f,z-0.216f,0.082f,0.012f,0.010f,rgb(55,39,48));
    kat_box(fb,x+0.075f,ky+1.452f,z-0.216f,0.082f,0.012f,0.010f,rgb(55,39,48));
    kat_ellipsoid(fb,x-0.135f,ky+1.365f,z-0.178f,0.045f,0.020f,0.012f,rgb(226,139,139));
    kat_ellipsoid(fb,x+0.135f,ky+1.365f,z-0.178f,0.045f,0.020f,0.012f,rgb(226,139,139));
    /* Mechones laterales finos que enmarcan el rostro. */
    kat_ellipsoid(fb,x-0.205f-wind*0.35f,ky+1.29f,z-0.105f,0.045f,0.22f,0.055f,hairlight);
    kat_ellipsoid(fb,x+0.205f-wind*0.35f,ky+1.29f,z-0.105f,0.045f,0.22f,0.055f,hair);
    /* Nariz y boca sutiles para que el rostro se lea a distancia. */
    kat_box(fb,x,ky+1.365f,z-0.190f,0.018f,0.018f,0.010f,rgb(208,139,126));
    kat_box(fb,x,ky+1.333f,z-0.190f,mouth_w,mouth_h,0.010f,rgb(137,65,78));
    /* Dusty: silueta felina mas definida, ojos luminosos y cola articulada.
       Se conserva intacto el modelo y la apariencia de Kat. */
    /* Dusty flota a la altura de Kat, con deriva lateral y profundidad suaves. */
    float dusty_drift=0.12f*sinf(anim_time*1.35f)+0.035f*sinf(anim_time*3.1f);
    /* Tras el dialogo, Dusty se coloca delante de Kat para guiarla a las escaleras. */
    float guide_motion=fminf(1.0f,move_amount*1.8f);
    float dusty_lead=(opening_stage==2 && chapter_stage==2)?
                     -1.10f-0.20f*guide_motion+0.16f*sinf(anim_time*1.7f):-0.02f;
    float dusty_depth=0.075f*cosf(anim_time*1.65f);
    float dy=ky+0.28f+0.095f*sinf(anim_time*2.7f)+0.025f*sinf(anim_time*5.1f);
    float tail=sinf(anim_time*3.5f)*0.18f+0.035f*sinf(anim_time*6.0f);
    float tail2=sinf(anim_time*3.5f+0.65f)*0.14f;
    Color dusty_shadow=rgb(24,22,39), dusty_mid=rgb(43,38,64), dusty_light=rgb(67,57,91);
    /* cuerpo compacto y pecho */
    kat_ellipsoid(fb,x+dusty_drift+0.72f,dy,z+dusty_depth+dusty_lead+0.37f,0.25f,0.16f,0.22f,dusty_shadow);
    kat_ellipsoid(fb,x+dusty_drift+0.70f,dy+0.035f,z+dusty_depth+dusty_lead+0.205f,0.15f,0.12f,0.10f,dusty_mid);
    /* cabeza y mejillas */
    kat_ellipsoid(fb,x+dusty_drift+0.72f,dy+0.19f,z+dusty_depth+dusty_lead+0.29f,0.17f,0.16f,0.15f,dusty_mid);
    kat_ellipsoid(fb,x+dusty_drift+0.62f,dy+0.145f,z+dusty_depth+dusty_lead+0.18f,0.075f,0.065f,0.07f,dusty_light);
    kat_ellipsoid(fb,x+dusty_drift+0.82f,dy+0.145f,z+dusty_depth+dusty_lead+0.18f,0.075f,0.065f,0.07f,dusty_light);
    /* orejas triangulares construidas con segmentos de malla */
    float ear_twitch=0.035f*sinf(anim_time*5.4f)+(dialogue?0.025f*sinf(anim_time*8.0f):0.0f);
    kat_ellipsoid(fb,x+dusty_drift+0.615f,dy+0.345f+ear_twitch,z+dusty_depth+dusty_lead+0.31f,0.055f,0.13f,0.055f,dusty_shadow);
    kat_ellipsoid(fb,x+dusty_drift+0.825f,dy+0.345f-ear_twitch,z+dusty_depth+dusty_lead+0.31f,0.055f,0.13f,0.055f,dusty_shadow);
    kat_ellipsoid(fb,x+dusty_drift+0.615f,dy+0.355f+ear_twitch,z+dusty_depth+dusty_lead+0.255f,0.025f,0.075f,0.018f,rgb(119,83,111));
    kat_ellipsoid(fb,x+dusty_drift+0.825f,dy+0.355f-ear_twitch,z+dusty_depth+dusty_lead+0.255f,0.025f,0.075f,0.018f,rgb(119,83,111));
    /* ojos claros y pupilas oscuras orientadas hacia la camara */
    kat_ellipsoid(fb,x+dusty_drift+0.665f,dy+0.205f,z+dusty_depth+dusty_lead+0.145f,0.043f,0.052f,0.025f,rgb(228,211,155));
    kat_ellipsoid(fb,x+dusty_drift+0.775f,dy+0.205f,z+dusty_depth+dusty_lead+0.145f,0.043f,0.052f,0.025f,rgb(228,211,155));
    kat_ellipsoid(fb,x+dusty_drift+0.670f,dy+0.205f,z+dusty_depth+dusty_lead+0.119f,0.014f,0.035f,0.012f,rgb(35,29,48));
    kat_ellipsoid(fb,x+dusty_drift+0.780f,dy+0.205f,z+dusty_depth+dusty_lead+0.119f,0.014f,0.035f,0.012f,rgb(35,29,48));
    kat_ellipsoid(fb,x+dusty_drift+0.72f,dy+0.115f,z+dusty_depth+dusty_lead+0.115f,0.025f,0.018f,0.018f,rgb(190,132,151));
    /* patas pequeñas visibles bajo el cuerpo */
    kat_ellipsoid(fb,x+dusty_drift+0.59f,dy-0.105f,z+dusty_depth+dusty_lead+0.28f,0.055f,0.10f,0.06f,dusty_shadow);
    kat_ellipsoid(fb,x+dusty_drift+0.84f,dy-0.105f,z+dusty_depth+dusty_lead+0.28f,0.055f,0.10f,0.06f,dusty_shadow);
    /* cola curvada en dos segmentos para dar movimiento */
    kat_ellipsoid(fb,x+dusty_drift+0.94f+tail*0.4f,dy+0.015f,z+dusty_depth+dusty_lead+0.45f,0.14f,0.055f,0.06f,dusty_mid);
    kat_ellipsoid(fb,x+dusty_drift+1.06f+tail,dy+0.075f+tail2,z+dusty_depth+dusty_lead+0.49f,0.12f,0.045f,0.05f,dusty_light);
    /* brillo tenue de gravedad alrededor de Dusty */
    if(gravity || opening_stage<2){
        for(int q=0;q<3;q++){
            float pulse=0.5f+0.5f*sinf(anim_time*3.2f+(float)q*2.1f);
            kat_ellipsoid(fb,x+dusty_drift+0.48f+(float)q*0.23f,dy+0.42f+pulse*0.045f,z+dusty_depth+dusty_lead+0.30f,
                          0.018f,0.025f,0.018f,rgb(118,205,220));
        }
    }
    /* particulas de gravedad alrededor de Kat al activar el poder */
    if(gravity || gravity_flash>0.0f)for(int i=0;i<12;i++){
        float a=anim_time*(2.2f+gravity_charge*0.7f)+(float)i*0.523599f;
        float rr=0.52f+0.10f*sinf(anim_time*3.0f+(float)i);
        float power=gravity?fminf(1.45f,1.0f+gravity_charge*0.45f):fminf(1.0f,gravity_flash/18.0f);
        ellipsoid(fb,x+cosf(a)*rr,ky+0.65f+sinf(a*1.3f)*0.52f,z+sinf(a)*0.42f,
                  0.025f+0.018f*power,0.035f+0.018f*power,0.025f+0.018f*power,
                  gravity?rgb(111+(int)(gravity_charge*28.0f),220,238):rgb(184,157,238));
    }
    }
    /* Tormenta ligera durante el encuentro con la mano gigante.
       Trazos cortos y deterministas: efecto barato para el rasterizador de 3DS. */
    if(!cinematic && chapter_stage>=10 && chapter_stage<=11){
        for(int i=0;i<34;i++){
            int rx=(i*71+(int)(anim_time*37.0f))%W;
            int ry=(i*43+(int)(anim_time*61.0f))%H;
            Color rain=(i%3==0)?rgb(151,176,194):rgb(104,133,157);
            for(int k=0;k<4;k++)put(fb,rx-k/2,ry+k,rain);
        }
        /* Relampago breve y discreto en el horizonte, sin tapar la accion. */
        float bolt=sinf(anim_time*0.72f+1.1f);
        if(bolt>0.985f){
            for(int k=0;k<18;k++){
                int bx=286+(k/4)*2+((k%4)>1?2:0);
                int by=18+k*3;
                put(fb,bx,by,rgb(218,224,235));
                put(fb,bx+1,by+1,rgb(218,224,235));
            }
        }    }
    /* camino y marcas */
    for(int i=-2;i<=2;i++)box(fb,(float)i*1.8f,0.0f,3.0f,0.07f,0.015f,2.0f,rgb(204,191,168));
    if(cinematic){for(int y=0;y<10;y++)for(int x=0;x<W;x++)put(fb,x,y,rgb(13,12,20));for(int y=230;y<H;y++)for(int x=0;x<W;x++)put(fb,x,y,rgb(13,12,20));}
}
static void map_disc(uint8_t *fb,int w,int h,int cx,int cy,int r,Color c);
static void draw_text_any(uint8_t *fb,int w,int h,int x,int y,const char *s,Color c,int scale,int maxw);
static void pixel_any(uint8_t *fb,int w,int h,int x,int y,Color c);
static void hud(uint8_t *fb,const char *s){
    /* HUD compacto: objetivo, gravedad, cristales y altura. */
    for(int y=194;y<240;y++)for(int x=8;x<392;x++){
        int i=(x*H+y)*3; fb[i]=24;fb[i+1]=19;fb[i+2]=32;
    }
    for(int x=8;x<392;x++)put(fb,x,194,rgb(218,192,153));
    const char *goal="EXPLORE PLAZA";
    if(chapter_stage==1)goal="FOLLOW DUSTY TO STAIRS";
    else if(chapter_stage==2)goal="CLIMB THE STAIRS";
    else if(chapter_stage<=2)goal="EXPLORE PLAZA";
    else if(chapter_stage<=5)goal="FIND AUJEAN";
    else if(chapter_stage<=8)goal="LEARN GRAVITY";
    else if(chapter_stage<=11)goal="STOP THE NEVI";
    else if(chapter_stage<=12)goal="RESCUE EUGIE";
    else if(chapter_stage==15)goal="HOLD THE HOUSE WITH GRAVITY";
    else if(chapter_stage<=15)goal="RETURN TO AUJEAN";
    else if(chapter_stage<=17)goal="FIND THE MYSTERIOUS DOOR";
    else goal="CHAPTER COMPLETE";
    draw_text_any(fb,W,H,16,201,"HEKSEVILLE",rgb(255,225,183),1,100);
    draw_text_any(fb,W,H,130,201,goal,rgb(255,245,224),1,235);
    /* Punto de objetivo pulsante para llamar la atencion sin tapar el texto. */
    float objective_pulse=0.5f+0.5f*sinf(anim_time*4.2f);
    map_disc(fb,W,H,118,207,2+(int)(objective_pulse*2.0f),rgb(230,181,112));
    draw_text_any(fb,W,H,16,216,(chapter_stage>=8 && gravity)?"GRAVITY: ACTIVE":(chapter_stage<8?"GRAVITY: LOCKED":"GRAVITY: NORMAL"),
                  (chapter_stage>=8 && gravity)?rgb(111,220,238):rgb(205,194,177),1,130);
    draw_text_any(fb,W,H,174,216,"GEMAS",rgb(255,190,220),1,48);
    for(int i=0;i<3;i++)map_disc(fb,W,H,232+i*11,220,3,
                  i<crystal_count?rgb(255,139,198):rgb(73,79,91));
    draw_text_any(fb,W,H,270,216,"ALT",rgb(220,205,180),1,22);
    int bar=(int)(fminf(7.0f,player_y)/7.0f*48.0f);
    for(int i=0;i<50;i++)put(fb,323+i,220,(i<bar)?rgb(111,220,238):rgb(65,66,78));
    (void)s;
}


static uint8_t glyph_row(char ch,int row){
    static const uint8_t g[26][5]={
      {2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},{7,4,6,4,7},
      {7,4,6,4,4},{3,4,5,5,3},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},
      {5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{5,7,7,7,5},{2,5,5,5,2},
      {6,5,6,4,4},{2,5,5,3,1},{6,5,6,5,5},{3,4,2,1,6},{7,2,2,2,2},
      {5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2},{7,1,2,4,7}
    };
    if(ch>='a'&&ch<='z')ch=(char)(ch-'a'+'A');
    if(ch>='A'&&ch<='Z')return (uint8_t)(g[ch-'A'][row]);
    switch(ch){
      case ' ': return 0; case ':': return row==1||row==3?2:0;
      case '.': return row==4?2:0; case ',': return row==4?2:(row==3?1:0);
      case '?': {static const uint8_t q[5]={6,1,2,0,2};return q[row];}
      case '!': return row==0||row==1||row==2||row==4?2:0;
      case '-': return row==2?7:0;
      case '0': {static const uint8_t a[5]={7,5,5,5,7};return a[row];}
      case '1': {static const uint8_t a[5]={2,6,2,2,7};return a[row];}
      case '2': {static const uint8_t a[5]={6,1,2,4,7};return a[row];}
      case '3': {static const uint8_t a[5]={6,1,2,1,6};return a[row];}
      default:return 0;
    }
}
static void pixel_any(uint8_t *fb,int w,int h,int x,int y,Color c){
    /* Coordenadas logicas apaisadas; el framebuffer 3DS usa columnas de 240 px. */
    if(!fb||x<0||x>=w||y<0||y>=h||y>=240)return;
    int i=(x*240+(239-y))*3; fb[i]=c.b;fb[i+1]=c.g;fb[i+2]=c.r;
}
static void draw_text_any(uint8_t *fb,int w,int h,int x,int y,const char *s,Color c,int scale,int maxw){
    int ox=x;
    while(*s){
        if(*s==' '){x+=4*scale;s++;continue;}
        if(x-ox+4*scale>maxw){x=ox;y+=7*scale;}
        for(int ry=0;ry<5;ry++){
            uint8_t bits=glyph_row(*s,ry);
            for(int rx=0;rx<3;rx++)if(bits&(1<<(2-rx)))
                for(int sy=0;sy<scale;sy++)for(int sx=0;sx<scale;sx++)
                    pixel_any(fb,w,h,x+rx*scale+sx,y+ry*scale+sy,c);
        }
        x+=4*scale;s++;
    }
}
static void map_disc(uint8_t *fb,int w,int h,int cx,int cy,int r,Color c);
/* Dialogue portrait panel intentionally stays clean until real PNG assets
   and a tested image-decoding path are integrated. Never draw pixel-art
   stand-ins for the supplied character illustrations. */

static const char *dialogue_body(const char *s){const char *p=strchr(s,':');return p?(p[1]==' '?p+2:p+1):s;}
static const char *dialogue_name(int n){
    if(n==1)return "DUSTY"; if(n==2)return "AUJEAN"; if(n==3)return "EUGIE";
    if(n==4)return "NEVI"; if(n==5)return "TUTORIAL"; if(n==6)return "CAPITULO 1"; return "KAT";
}
static int dialogue_speaker(int n){
    if(n==1 || n==24)return 1;
    if(n==25)return 6;
    if(n==6 || n==8 || n==20)return 2;
    if(n==16 || n==17 || n==19)return 3;
    if(n==15)return 4;
    if(n==9 || n==10 || n==11 || n==13)return 5;
    return 0;
}
static void draw_dialogue_top(uint8_t *fb){
    if(!dialogue || line<0 || line>=26)return;
    for(int y=187;y<239;y++)for(int x=7;x<393;x++)pixel_any(fb,W,H,x,y,rgb(24,19,32));
    for(int x=7;x<393;x++){pixel_any(fb,W,H,x,187,rgb(218,192,153));pixel_any(fb,W,H,x,188,rgb(218,192,153));}
    int who=dialogue_speaker(line);
    for(int y=194;y<234;y++)for(int x=18;x<78;x++)pixel_any(fb,W,H,x,y,rgb(58,48,58));
    /* Sin retratos pixel-art provisionales: se añadiran ilustraciones PNG reales. */
    (void)who;
    draw_text_any(fb,W,H,91,192,dialogue_name(who),rgb(218,192,153),1,250);
    const char *body=dialogue_body(talk[line]); size_t len=strlen(body);
    size_t shown=(size_t)(dialogue_ticks); if(shown>len)shown=len;
    char visible[256]; if(shown>sizeof(visible)-1)shown=sizeof(visible)-1;
    memcpy(visible,body,shown); visible[shown]='\0';
    draw_text_any(fb,W,H,91,202,visible,rgb(255,245,224),2,292);
    if(shown>=len && ((dialogue_ticks/24)&1)==0){pixel_any(fb,W,H,382,229,rgb(218,192,153));pixel_any(fb,W,H,383,230,rgb(218,192,153));}
}
static void start_dialogue(int first,int last,int after_stage){
    /* Detener el impulso al entrar en una conversacion para que Kat no se deslice. */
    vx=0.0f; vz=0.0f; walk_vx=0.0f; walk_vz=0.0f; move_amount=0.0f;
    dialogue=true;line=first;dialogue_end=last;dialogue_after_stage=after_stage;dialogue_ticks=0;
}
static bool save_game(void);
static void advance_dialogue(void){
    if(!dialogue)return;
    size_t len=strlen(dialogue_body(talk[line]));
    if((size_t)(dialogue_ticks)<len){dialogue_ticks=(int)len;return;}
    if(line<dialogue_end){line++;dialogue_ticks=0;return;}
    dialogue=false;
    if(dialogue_after_stage>=0){
        chapter_stage=dialogue_after_stage;
        /* Guardado automatico en hitos seguros del capitulo, no solo al final. */
        if(chapter_stage==3 || chapter_stage==6 || chapter_stage==8 ||
           chapter_stage==12 || chapter_stage==16 || chapter_stage==18)
            save_game();
    }
    dialogue_after_stage=-1;dialogue_ticks=0;
}
static void map_pixel(uint8_t *fb,int w,int h,int x,int y,Color c){
    /* gfxGetFramebuffer entrega memoria column-major: stride vertical fijo 240. */
    if(!fb||x<0||x>=w||y<0||y>=h||y>=240)return;
    int i=(x*240+(239-y))*3; fb[i]=c.b; fb[i+1]=c.g; fb[i+2]=c.r;
}
static void map_rect(uint8_t *fb,int w,int h,int x,int y,int rw,int rh,Color c){
    for(int xx=x;xx<x+rw;xx++)for(int yy=y;yy<y+rh;yy++)map_pixel(fb,w,h,xx,yy,c);
}
static void map_disc(uint8_t *fb,int w,int h,int cx,int cy,int r,Color c){
    for(int x=-r;x<=r;x++)for(int y=-r;y<=r;y++)if(x*x+y*y<=r*r)map_pixel(fb,w,h,cx+x,cy+y,c);
}
static void audio_init_steps(void){
    if(ndspInit()!=0)return;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnReset(0);
    ndspChnSetInterp(0,NDSP_INTERP_LINEAR);
    ndspChnSetRate(0,22050.0f);
    ndspChnSetFormat(0,NDSP_FORMAT_MONO_PCM16);
    memset(&step_wave,0,sizeof(step_wave));
    audio_ready=true;
}
static void play_footstep(void){
    if(!audio_ready || !footsteps_enabled)return;
    if(step_wave.status!=NDSP_WBUF_FREE && step_wave.status!=NDSP_WBUF_DONE)return;
    float frequency=chapter_stage<3?118.0f:(chapter_stage>=13?82.0f:94.0f);
    for(int i=0;i<1102;i++){
        float t=(float)i/22050.0f;
        float envelope=expf(-t*42.0f);
        float tone=sinf(2.0f*PI*frequency*t);
        float grit=sinf(2.0f*PI*(frequency*2.7f)*t);
        step_pcm[i]=(int16_t)((tone*0.72f+grit*0.18f)*envelope*5200.0f);
    }
    DSP_FlushDataCache(step_pcm,sizeof(step_pcm));
    memset(&step_wave,0,sizeof(step_wave));
    step_wave.data_vaddr=step_pcm;
    step_wave.nsamples=1102;
    step_wave.looping=false;
    ndspChnWaveBufAdd(0,&step_wave);
}
static int map_sx(int x,int w){ return (int)((float)x*(float)w/320.0f); }
static int map_sy(int y,int h){ return (int)((float)y*(float)h/240.0f); }
static int map_sr(int r,int w,int h){
    int rw=(int)((float)r*(float)w/320.0f);
    int rh=(int)((float)r*(float)h/240.0f);
    int out=rw<rh?rw:rh;
    return out<1?1:out;
}
static void map_rect_ref(uint8_t *fb,int w,int h,int x,int y,int rw,int rh,Color c){
    int x0=map_sx(x,w),y0=map_sy(y,h);
    int x1=map_sx(x+rw,w),y1=map_sy(y+rh,h);
    map_rect(fb,w,h,x0,y0,x1-x0,y1-y0,c);
}
static void map_disc_ref(uint8_t *fb,int w,int h,int x,int y,int r,Color c){
    map_disc(fb,w,h,map_sx(x,w),map_sy(y,h),map_sr(r,w,h),c);
}
static void draw_map(void){
    u16 w=0,h=0;
    uint8_t *fb=gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,&w,&h);
    if(!fb)return; w=320; h=240;
    map_rect(fb,w,h,0,0,(int)w,(int)h,rgb(31,38,51));
    /* Panel superior del mapa con contador compacto de gemas. */
    map_rect_ref(fb,w,h,12,10,296,19,rgb(24,23,34));
    draw_text_any(fb,w,h,20,15,"HEKSEVILLE",rgb(255,225,183),1,95);
    draw_text_any(fb,w,h,220,15,"GEMAS",rgb(255,190,220),1,48);
    for(int g=0;g<3;g++)map_disc_ref(fb,w,h,276+g*10,19,3,
        g<crystal_count?rgb(255,139,198):rgb(82,67,82));
    /* Plano dibujado en coordenadas logicas 320x240 y escalado al framebuffer real. */
    for(int x=12;x<320;x+=42)map_rect_ref(fb,w,h,x,8,5,224,rgb(91,83,83));
    for(int y=12;y<240;y+=38)map_rect_ref(fb,w,h,8,y,304,5,rgb(91,83,83));
    map_rect_ref(fb,w,h,30,36,260,166,rgb(137,112,91));
    map_rect_ref(fb,w,h,72,48,176,142,rgb(177,145,111));
    map_rect_ref(fb,w,h,155,48,8,142,rgb(204,177,139));
    map_rect_ref(fb,w,h,72,115,176,7,rgb(204,177,139));
    map_disc_ref(fb,w,h,160,119,23,rgb(104,133,132));
    map_disc_ref(fb,w,h,160,119,15,rgb(77,160,153));
    map_rect_ref(fb,w,h,22,38,13,166,rgb(47,107,128));
    for(int i=0;i<3;i++)if(!crystals[i]){
        int cx=(int)(160.0f+(-3.0f+(float)i*3.0f)*8.0f);
        int cy=(int)(120.0f-(-4.8f)*8.0f);
        map_disc_ref(fb,w,h,cx,cy,6,rgb(105,42,83));
        map_disc_ref(fb,w,h,cx,cy,3,rgb(255,139,198));
    }
    if(chapter_stage==1 || chapter_stage==2){
        /* Marcador pulsante de las escaleras mientras Dusty guia a Kat. */
        int pulse=4+(int)(2.0f*(0.5f+0.5f*sinf(anim_time*4.0f)));
        map_disc_ref(fb,w,h,160,184,pulse,rgb(246,194,91));
    }
    if(chapter_stage>=12 && chapter_stage<=13){
        int ex=(int)(160.0f+child_x*8.0f),ey=(int)(120.0f-child_z*8.0f);
        map_disc_ref(fb,w,h,ex,ey,7,rgb(246,194,91));
    }else if(chapter_stage>=14 && chapter_stage<=15 && house_fall_progress<1.0f){
        map_disc_ref(fb,w,h,193,142,7,rgb(246,194,91));
    }else if(chapter_stage>=17){
        map_disc_ref(fb,w,h,218,190,7,rgb(174,137,235));
    }else if(mission>=1){
        map_disc_ref(fb,w,h,160,42,6,rgb(246,194,91));
    }
    int kx=map_sx((int)(160.0f+px*8.0f),(int)w);
    int ky=map_sy((int)(120.0f-pz*8.0f),(int)h);
    int marker=map_sr(7,(int)w,(int)h);
    map_disc(fb,(int)w,(int)h,kx,ky,marker+3,rgb(28,29,43));
    map_disc(fb,(int)w,(int)h,kx,ky,marker,rgb(255,238,177));
    float dx=sinf(yaw),dy=-cosf(yaw);
    for(int n=1;n<=16;n++)
        map_pixel(fb,(int)w,(int)h,
            kx+map_sx((int)(dx*n), (int)w),
            ky+map_sy((int)(dy*n), (int)h),rgb(255,255,245));
    map_rect_ref(fb,w,h,4,4,312,2,rgb(218,192,153));
    map_rect_ref(fb,w,h,4,234,312,2,rgb(218,192,153));
    map_rect_ref(fb,w,h,4,4,2,232,rgb(218,192,153));
    map_rect_ref(fb,w,h,314,4,2,232,rgb(218,192,153));
}

static void draw_eye(gfx3dSide_t side,float eye){
    u16 w=0,h=0; uint8_t *fb=gfxGetFramebuffer(GFX_TOP,side,&w,&h);
    if(fb){
        w=400;h=240;scene(fb,eye);
        if(!cinematic)hud(fb,gravity?"GRAVEDAD ALTERADA":"HEKSEVILLE");
        draw_dialogue_top(fb);
        if(cinematic){
            /* Letterbox discreto para dar lenguaje cinematografico a las escenas. */
            map_rect(fb,w,h,0,0,w,12,rgb(13,12,20));
            map_rect(fb,w,h,0,228,w,12,rgb(13,12,20));
            map_rect(fb,w,h,0,12,w,1,rgb(94,78,91));
            map_rect(fb,w,h,0,227,w,1,rgb(94,78,91));
        }
        /* Fundido cinematografico: oculta el corte entre la manzana y el despertar. */
        int fade=0;
        if(cinematic && opening_stage==0 && cinematic_frame>=490)
            fade=(cinematic_frame-490)*255/20;
        else if(cinematic && opening_stage==1 && cinematic_frame<24)
            fade=(24-cinematic_frame)*255/24;
        if(fade>255)fade=255;
        if(fade>0){
            int keep=255-fade;
            for(int p=0;p<W*H*3;p++)fb[p]=(uint8_t)(((int)fb[p]*keep)/255);
        }
    }
}
typedef struct {
    uint32_t magic,version;
    int chapter_stage,mission,navi_hp,crystal_count;
    float px,pz,player_y,vy,vx,vz,yaw,house_fall_progress,child_x,child_z;
    uint8_t crystals[3];
} SaveData;
static bool paused=false,save_exists=false,title_screen=true;
static int save_notice=0;
static int selected_slot=0;
static bool slot_exists[3]={false,false,false};
static char slot_path[64];
static const char *slot_file(int slot){
    snprintf(slot_path,sizeof(slot_path),"sdmc:/3ds/GravityRush3DS/slot%d.dat",slot+1);
    return slot_path;
}
static bool valid_save_file(const char *path){
    FILE *fp=fopen(path,"rb");
    if(!fp)return false;
    SaveData d={0};
    bool ok=fread(&d,sizeof(d),1,fp)==1;
    int extra=fgetc(fp);
    fclose(fp);
    if(!ok || extra!=EOF || d.magic!=0x47525333u || d.version!=1)return false;
    if(d.chapter_stage<0 || d.chapter_stage>18 || d.mission<0 || d.mission>3 ||
       d.navi_hp<0 || d.navi_hp>3 || d.crystal_count<0 || d.crystal_count>3)return false;
    if(!isfinite(d.px)||!isfinite(d.pz)||!isfinite(d.player_y)||!isfinite(d.vy)||
       !isfinite(d.vx)||!isfinite(d.vz)||!isfinite(d.yaw)||
       !isfinite(d.house_fall_progress)||!isfinite(d.child_x)||!isfinite(d.child_z))return false;
    if(d.px < -9.5f || d.px > 9.5f || d.pz < -11.5f || d.pz > 6.5f ||
       d.player_y < 0.0f || d.player_y > 7.5f || d.house_fall_progress < 0.0f ||
       d.house_fall_progress > 1.01f)return false;
    return true;
}
static void scan_slots(void){
    mkdir("sdmc:/3ds",0777);
    mkdir("sdmc:/3ds/GravityRush3DS",0777);
    save_exists=false;
    for(int i=0;i<3;i++){
        const char *path=slot_file(i);
        slot_exists[i]=valid_save_file(path);
        save_exists=save_exists||slot_exists[i];
    }
    /* Importacion unica del guardado antiguo a la ranura 1. */
    if(!save_exists && valid_save_file("sdmc:/3ds/GravityRush3DS/save.dat")){
        FILE *src=fopen("sdmc:/3ds/GravityRush3DS/save.dat","rb");
        FILE *dst=fopen(slot_file(0),"wb");
        if(src && dst){
            char buffer[256]; size_t n; bool ok=true;
            while((n=fread(buffer,1,sizeof(buffer),src))>0)
                if(fwrite(buffer,1,n,dst)!=n){ok=false;break;}
            if(ferror(src))ok=false;
            if(fclose(src)!=0)ok=false;
            if(fclose(dst)!=0)ok=false;
            if(ok)slot_exists[0]=save_exists=true;
        }else{
            if(src)fclose(src);
            if(dst)fclose(dst);
        }
    }
}
static int pause_page=0, pause_selection=0;
static int camera_sensitivity=2;
static bool invert_camera=false;
static bool save_game(void){
    mkdir("sdmc:/3ds",0777);
    mkdir("sdmc:/3ds/GravityRush3DS",0777);
    SaveData d={0};
    d.magic=0x47525333u; d.version=1;
    d.chapter_stage=chapter_stage; d.mission=mission; d.navi_hp=navi_hp;
    d.crystal_count=crystal_count;
    d.px=px; d.pz=pz; d.player_y=player_y; d.vy=vy; d.vx=vx; d.vz=vz; d.yaw=yaw;
    d.house_fall_progress=house_fall_progress; d.child_x=child_x; d.child_z=child_z;
    for(int i=0;i<3;i++)d.crystals[i]=(uint8_t)crystals[i];
    char path[64],temp[80],backup[80];
    snprintf(path,sizeof(path),"sdmc:/3ds/GravityRush3DS/slot%d.dat",selected_slot+1);
    snprintf(temp,sizeof(temp),"%s.tmp",path);
    snprintf(backup,sizeof(backup),"%s.bak",path);
    FILE *fp=fopen(temp,"wb");
    if(!fp)return false;
    bool ok=fwrite(&d,sizeof(d),1,fp)==1;
    if(fflush(fp)!=0)ok=false;
    if(fclose(fp)!=0)ok=false;
    if(!ok){remove(temp);return false;}
    bool had_old=false;
    FILE *old=fopen(path,"rb");
    if(old){
        fclose(old);
        remove(backup);
        if(rename(path,backup)!=0){remove(temp);return false;}
        had_old=true;
    }
    if(rename(temp,path)!=0){
        if(had_old)rename(backup,path);
        remove(temp);
        return false;
    }
    if(had_old)remove(backup);
    slot_exists[selected_slot]=true;
    save_exists=true;
    return true;
}
static bool load_game(void){
    FILE *fp=fopen(slot_file(selected_slot),"rb");
    if(!fp)return false;
    SaveData d={0};
    bool ok=fread(&d,sizeof(d),1,fp)==1;
    int extra=fgetc(fp);
    fclose(fp);
    if(!ok || extra!=EOF || d.magic!=0x47525333u || d.version!=1 ||
       d.chapter_stage<0 || d.chapter_stage>18 || d.mission<0 || d.mission>3 ||
       d.navi_hp<0 || d.navi_hp>3 || d.crystal_count<0 || d.crystal_count>3 ||
       !isfinite(d.px)||!isfinite(d.pz)||!isfinite(d.player_y)||!isfinite(d.vy)||
       !isfinite(d.vx)||!isfinite(d.vz)||!isfinite(d.yaw)||
       !isfinite(d.house_fall_progress)||!isfinite(d.child_x)||!isfinite(d.child_z) ||
       d.px < -9.5f || d.px > 9.5f || d.pz < -11.5f || d.pz > 6.5f ||
       d.player_y < 0.0f || d.player_y > 7.5f || d.house_fall_progress < 0.0f ||
       d.house_fall_progress > 1.01f)return false;
    chapter_stage=d.chapter_stage; dumpster_exit=(d.chapter_stage>=3); mission=d.mission; navi_hp=d.navi_hp;
    crystal_count=d.crystal_count;
    px=d.px; pz=d.pz; player_y=d.player_y; vy=d.vy; vx=d.vx; vz=d.vz; yaw=d.yaw;
    house_fall_progress=d.house_fall_progress; child_x=d.child_x; child_z=d.child_z;
    for(int i=0;i<3;i++)crystals[i]=d.crystals[i]!=0;
    cinematic=false; opening_stage=2; dialogue=false; gravity=false;
    camera_y=1.68f; camera_pitch=0.20f; cinematic_focal=205.0f;
    slot_exists[selected_slot]=true;
    save_exists=true;
    return true;
}
int main(void){
    gfxInitDefault(); gfxSet3D(false);
    audio_init_steps();
    scan_slots();
    while(aptMainLoop()){
        hidScanInput(); u32 down=hidKeysDown(),held=hidKeysHeld();
        /* Reloj global de animacion: NPC, Dusty y efectos siguen vivos incluso sin mover a Kat. */
        if(!paused && !title_screen) anim_time+=0.060f;
        circlePosition pad; hidCircleRead(&pad);
        circlePosition cpad; hidCstickRead(&cpad);
        if(title_screen){
            if(down&KEY_UP)selected_slot=(selected_slot+2)%3;
            if(down&KEY_DOWN)selected_slot=(selected_slot+1)%3;
            if(down&KEY_A){
                if(slot_exists[selected_slot]){
                    if(load_game()){title_screen=false;loading_frames=40;}
                }else{
                    title_screen=false;loading_frames=40;cinematic=true;cinematic_frame=0;opening_stage=0;apple_y=5.8f;
                    px=0;pz=0;player_y=0;vy=0;vx=0;vz=0;yaw=0;gravity=false;
                    chapter_stage=0;dumpster_exit=false;mission=0;navi_hp=3;crystal_count=0;house_fall_progress=0;house_resist=0;
                    child_x=5.6f;child_z=-7.4f;for(int i=0;i<3;i++)crystals[i]=false;
                    dialogue=false;line=0;camera_y=2.05f;camera_pitch=0.22f;cinematic_focal=205.0f;
                }
            }
        }
        if(!title_screen && cinematic && (down&KEY_START)){
            /* START salta la escena actual; no cierra la aplicacion. */
            if(opening_stage==0){
                opening_stage=1; cinematic_frame=0;
                camera_y=1.85f; cinematic_focal=205.0f; yaw=0.0f;
            }else{
                cinematic=false; opening_stage=2; cinematic_frame=0;
                camera_y=2.4f; cinematic_focal=190.0f; yaw=0.0f;
                start_dialogue(0,5,1);
            }
        }
        if(!title_screen && cinematic){
            cinematic_frame++;
            if(opening_stage==1){
                /* Plano cinematografico: primerisimo plano del rostro de Kat y
                   zoom-out continuo que revela el basurero y a Dusty a su lado. */
                if(cinematic_frame<78){
                    float t=(float)cinematic_frame/78.0f;
                    camera_y=1.47f+0.025f*sinf((float)cinematic_frame*0.035f);
                    cinematic_focal=318.0f+5.0f*sinf(t*PI);
                    yaw=-0.018f+0.012f*t;
                }else if(cinematic_frame<245){
                    float t=(float)(cinematic_frame-78)/167.0f;
                    float ease=t*t*(3.0f-2.0f*t);
                    camera_y=1.49f+0.52f*ease;
                    cinematic_focal=318.0f-140.0f*ease;
                    yaw=-0.006f-0.035f*ease;
                }else{
                    float t=fminf(1.0f,(float)(cinematic_frame-245)/85.0f);
                    camera_y=2.01f+0.035f*sinf((float)cinematic_frame*0.022f);
                    cinematic_focal=178.0f+2.0f*t;
                    yaw=-0.041f+0.035f*t;
                }
                if(cinematic_frame>=330){
                    /* Entregar el control con Kat ya de pie y la fisica reiniciada.
                       Evita heredar una pose/velocidad residual de la escena de despertar. */
                    cinematic=false; opening_stage=2; chapter_stage=0;
                    px=0.0f; pz=0.0f; player_y=0.0f; vy=0.0f;
                    vx=0.0f; vz=0.0f; walk_vx=0.0f; walk_vz=0.0f; move_amount=0.0f;
                    camera_y=1.95f; camera_pitch=0.22f;
                    cinematic_focal=178.0f; yaw=0.0f;
                    start_dialogue(0,5,1);
                }
            } else if(cinematic_frame<100){
                float t=(float)cinematic_frame/100.0f;                cinematic_focal=166.0f+26.0f*t;
                camera_y=2.05f+sinf((float)cinematic_frame*0.014f)*0.10f;
                yaw=sinf((float)cinematic_frame*0.008f)*0.095f;
            } else if(cinematic_frame<310){
                float t=(float)(cinematic_frame-100)/210.0f;
                cinematic_focal=192.0f+48.0f*t;
                apple_y=5.8f-4.95f*(t*t*(3.0f-2.0f*t));
                camera_y=2.12f+(5.8f-apple_y)*0.12f;
                yaw=sinf((float)cinematic_frame*0.010f)*0.065f;
            } else if(cinematic_frame<385){
                float t=(float)(cinematic_frame-310)/75.0f;
                apple_y=0.85f+fabsf(sinf(t*PI))*0.22f*(1.0f-t);
                cinematic_focal=240.0f+10.0f*sinf(t*PI);
                camera_y=2.78f+sinf(t*PI)*0.06f;
                yaw=0.035f-sinf(t*PI)*0.035f;
            } else if(cinematic_frame<510){
                float t=(float)(cinematic_frame-385)/125.0f;
                cinematic_focal=250.0f-60.0f*(t*t*(3.0f-2.0f*t));
                camera_y=2.78f-0.42f*t;
                yaw=0.035f*(1.0f-t);
            } else {
                opening_stage=1; cinematic_frame=0;
                camera_y=1.85f; cinematic_focal=205.0f; yaw=0.0f;
            }
        }
        if(!title_screen && dialogue && !paused && !cinematic)dialogue_ticks+=2;
        if(step_timer>0.0f)step_timer-=0.060f;
        if(landing_pose>0.0f)landing_pose*=0.78f;
        /* La camara responde al impulso: leve balanceo lateral y zoom por
           velocidad, ambos suavizados para conservar la lectura del escenario. */
        {
            float target_roll=gravity?sinf(gravity_dir_yaw-yaw)*0.16f:0.0f;
            float speed=sqrtf(vx*vx+vy*vy+vz*vz);
            float target_zoom=gravity?fminf(18.0f,speed*360.0f):0.0f;
            gravity_camera_roll+=(target_roll-gravity_camera_roll)*0.055f;
            gravity_camera_zoom+=(target_zoom-gravity_camera_zoom)*0.075f;
        }
        if(landing_dust>0.0f)landing_dust*=0.82f;
        if(landing_pose<0.015f)landing_pose=0.0f;
        if(gravity_flash>0.0f)gravity_flash-=1.0f;
        if(gravity && (held&KEY_X)){gravity_charge+=0.035f;if(gravity_charge>1.0f)gravity_charge=1.0f;}
        else gravity_charge*=0.90f;
        if(!title_screen && !cinematic && !paused && !dialogue && move_amount>0.58f && player_y<0.08f && step_timer<=0.0f){
            play_footstep(); step_timer=0.34f; step_count++;
        }
        if(!title_screen && !cinematic && (down&KEY_START)){paused=!paused;pause_page=0;pause_selection=0;}
        if(paused){
            if(pause_page==0){
                if(down&KEY_UP)pause_selection=(pause_selection+5)%6;
                if(down&KEY_DOWN)pause_selection=(pause_selection+1)%6;
                if(down&KEY_B){paused=false;save_notice=0;}
                if(down&KEY_A){
                    if(pause_selection==0){paused=false;save_notice=0;}
                    else if(pause_selection==1)pause_page=1;
                    else if(pause_selection==2)pause_page=2;
                    else if(pause_selection==3){pause_page=3;pause_selection=0;}
                    else if(pause_selection==4)pause_page=4;
                    else if(pause_selection==5){title_screen=true;paused=false;pause_page=0;dialogue=false;cinematic=false;gravity=false;}
                }
            }else if(pause_page==3){
                if(down&KEY_UP)pause_selection=(pause_selection+5)%6;
                if(down&KEY_DOWN)pause_selection=(pause_selection+1)%6;
                if(pause_selection==0){
                    if(down&KEY_L)camera_sensitivity--;
                    if(down&KEY_R)camera_sensitivity++;
                    if(camera_sensitivity<1)camera_sensitivity=1;
                    if(camera_sensitivity>4)camera_sensitivity=4;
                }else if(pause_selection==1 && (down&KEY_A))invert_camera=!invert_camera;
                else if(pause_selection==2){
                    if(down&KEY_L)render_distance=render_distance==8?16:render_distance==16?12:8;
                    if(down&KEY_R)render_distance=render_distance==8?12:render_distance==12?16:8;
                }else if(pause_selection==3 && (down&KEY_A))shadows_enabled=!shadows_enabled;
                else if(pause_selection==4 && (down&KEY_A))wind_enabled=!wind_enabled;
                else if(pause_selection==5 && (down&KEY_A))footsteps_enabled=!footsteps_enabled;
                if(down&KEY_B){pause_page=0;pause_selection=3;}
            }else{
                if(down&KEY_B || down&KEY_A){pause_page=0;pause_selection=0;}
            }
        }

        if(!title_screen && !cinematic && !paused && chapter_stage>=8 && (down&KEY_X)){
            gravity=!gravity;
            gravity_flash=24.0f;
        }
        if(chapter_stage<8){gravity=false;vx=0.0f;vz=0.0f;}
        if(!title_screen && !cinematic && !paused && down&KEY_B && player_y<=0.02f){vy=0.055f;}
        if(!title_screen && !cinematic && !paused && down&KEY_Y){dialogue=!dialogue;}
        if(!title_screen && !cinematic && !paused && (down&KEY_A)){if(dialogue)advance_dialogue();else if(chapter_stage==10){float dx=px-5.0f,dz=pz+6.2f;if(dx*dx+dz*dz<5.0f && navi_hp>0){navi_hp--;attack_flash=0.18f;if(navi_hp<=0)start_dialogue(15,15,12);}}}
        if(!title_screen && !cinematic && !paused && (held&KEY_L) && !(held&(KEY_UP|KEY_DOWN)))yaw+=(invert_camera?1.0f:-1.0f)*(0.0070f*(float)camera_sensitivity);
        if(!title_screen && !cinematic && !paused && (held&KEY_R))yaw+=(invert_camera?-1.0f:1.0f)*(0.0070f*(float)camera_sensitivity);
        /* En 2DS original, L + cruceta arriba/abajo inclina la camara. */
        if(!title_screen && !cinematic && !paused && (held&KEY_L)){
            if(held&KEY_UP)camera_pitch+=0.006f*(float)camera_sensitivity;
            if(held&KEY_DOWN)camera_pitch-=0.006f*(float)camera_sensitivity;
            if(camera_pitch<0.14f)camera_pitch=0.14f;
            if(camera_pitch>0.42f)camera_pitch=0.42f;
        }
        /* C-stick: control independiente de la orientacion vertical de la camara.
           En modelos sin C-stick el control L/R sigue disponible. */
        if(!title_screen && !cinematic && !paused){
            float cx=(float)cpad.dx, cy=(float)cpad.dy;
            if(fabsf(cx)>24.0f)yaw+=(invert_camera?-1.0f:1.0f)*(cx/156.0f)*0.022f*(float)camera_sensitivity;
            if(fabsf(cy)>24.0f){camera_pitch-=(cy/156.0f)*0.007f*(float)camera_sensitivity;
                if(camera_pitch<0.14f)camera_pitch=0.14f;
                if(camera_pitch>0.42f)camera_pitch=0.42f;}
        }
        if(!title_screen && !cinematic && !paused && !dialogue){
            /* Movimiento robusto: Circle Pad con zona muerta y cruceta como respaldo. */
            float rawx=(float)pad.dx, rawy=(float)pad.dy;
            if(fabsf(rawx)<18.0f)rawx=0.0f;
            if(fabsf(rawy)<18.0f)rawy=0.0f;
            float mx=(rawx/156.0f)*0.085f;
            float mz=-(rawy/156.0f)*0.085f;
            if(held&KEY_LEFT)mx-=0.085f;
            if(held&KEY_RIGHT)mx+=0.085f;
            if(!(held&KEY_L) && (held&KEY_UP))mz+=0.085f;
            if(!(held&KEY_L) && (held&KEY_DOWN))mz-=0.085f;
            float move_len=sqrtf(mx*mx+mz*mz);
            if(move_len>0.085f){mx*=0.085f/move_len;mz*=0.085f/move_len;}
            /* Respuesta mas directa: acelera y frena sin dejar a Kat patinando. */
            walk_vx+=(mx-walk_vx)*0.52f;
            walk_vz+=(mz-walk_vz)*0.52f;
            float smooth_len=sqrtf(walk_vx*walk_vx+walk_vz*walk_vz);
            move_amount=fminf(1.0f,smooth_len/0.085f);
            px+=walk_vx*cosf(yaw)+walk_vz*sinf(yaw);
            pz+=walk_vz*cosf(yaw)-walk_vx*sinf(yaw);
            if(px < -9.0f){px=-9.0f;walk_vx=0.0f;}
            if(px > 9.0f){px=9.0f;walk_vx=0.0f;}
            if(pz < -11.0f){pz=-11.0f;walk_vz=0.0f;}
            if(pz > 6.0f){pz=6.0f;walk_vz=0.0f;}
            /* La altura acompana cada peldano con una rampa suave y reversible. */
            if(chapter_stage==2){
                float stair_progress=(-pz-4.55f)/3.45f;
                if(stair_progress<0.0f)stair_progress=0.0f;
                if(stair_progress>1.0f)stair_progress=1.0f;
                player_y=2.05f*stair_progress;
            }else if(chapter_stage<8){player_y=0.0f;}
            for(int i=0;i<3;i++)if(chapter_stage>=3 && !crystals[i]){
                float cx=-3.0f+(float)i*3.0f;
                float dx=px-cx, dz=pz+4.8f;
                if(dx*dx+dz*dz<0.72f && fabsf(player_y-0.35f)<1.25f){
                    crystals[i]=true;
                    if(crystal_count<3)crystal_count++;
                    gem_pickup_flash=48; gem_pickup_index=i;
                    save_notice=75;
                    save_game();
                }
            }
        }
        if(!title_screen && !cinematic && !paused && (down&KEY_TOUCH)){
            touchPosition t;hidTouchRead(&t);
            if(dialogue && t.px>=74 && t.px<=246 && t.py>=184 && t.py<=220){
                advance_dialogue();
            }
        }
        if(!title_screen && !cinematic && !paused && chapter_stage>=8 && held&KEY_TOUCH && !dialogue){
            touchPosition t;hidTouchRead(&t);
            /* La pantalla tactil apunta el impulso gravitatorio:
               izquierda/derecha orienta el rumbo; arriba/abajo inclina el impulso. */
            gravity_dir_yaw=((float)t.px/320.0f-0.5f)*PI;
            gravity_dir_pitch=(0.5f-(float)t.py/240.0f)*PI;
            if(gravity_dir_pitch>1.45f)gravity_dir_pitch=1.45f;
            if(gravity_dir_pitch< -1.45f)gravity_dir_pitch=-1.45f;
            gravity=true;
        }
        /* La fisica gravitatoria solo existe tras el tutorial de Dusty.
           Antes de obtener poderes, Kat camina sin acumular velocidad vertical. */
        if(!title_screen && !cinematic && !paused && !dialogue && chapter_stage>=8){
            if(gravity){
                float cp=cosf(gravity_dir_pitch);
                float boost=1.0f+gravity_charge*0.85f;
                vx+=sinf(gravity_dir_yaw)*cp*0.0014f*boost;
                vy+=sinf(gravity_dir_pitch)*0.0014f*boost;
                vz+=cosf(gravity_dir_yaw)*cp*0.0014f*boost;
                float cap=0.035f+gravity_charge*0.010f;
                if(vx>cap)vx=cap;if(vx< -cap)vx=-cap;
                if(vy>cap)vy=cap;if(vy< -cap)vy=-cap;
                if(vz>cap)vz=cap;if(vz< -cap)vz=-cap;
            }else{
                vy-=0.0024f;if(vy< -0.045f)vy=-0.045f;
                vx*=0.94f;vz*=0.94f;
            }
        }else if(chapter_stage<8 && (player_y>0.0f || vy>0.0f)){
            /* El salto normal funciona antes de desbloquear la gravedad. */
            vy-=0.0024f;
            if(vy< -0.045f)vy=-0.045f;
            vx=0.0f; vz=0.0f;
        }else if(!gravity){
            /* En reposo, detener el impulso sin anular un salto en curso. */
            if(player_y<=0.0f)vy=0.0f;
            vx*=0.70f; vz*=0.70f;
        }
        if(!cinematic && !paused){
            if(attack_flash>0.0f)attack_flash-=0.06f;
            if(chapter_stage==1 && !dialogue && pz<-3.75f){
                start_dialogue(26,28,2);
            }
            if(chapter_stage==2 && !dumpster_exit && !dialogue && pz<-8.25f){
                /* Solo aqui, al completar fisicamente las escaleras, cambia el escenario. */
                dumpster_exit=true; chapter_stage=3; px=0.0f; pz=0.0f; player_y=0.0f; vy=0.0f;
                walk_vx=0.0f; walk_vz=0.0f; move_amount=0.0f;
                camera_y=1.68f; camera_pitch=0.20f; yaw=0.0f;
                start_dialogue(9,9,4);
            }
            if(chapter_stage==3 && !dialogue)start_dialogue(9,9,4);
            if(chapter_stage==4 && move_amount>0.15f)start_dialogue(10,10,6);
            if(chapter_stage==6 && !dialogue && (down&KEY_B))start_dialogue(11,11,8);
            if(chapter_stage==8 && gravity && player_y>0.7f)start_dialogue(12,14,10);
            if(chapter_stage==12 && !dialogue){float dx=px-child_x,dz=pz-child_z;if(dx*dx+dz*dz<2.2f)start_dialogue(16,16,13);}
            if(chapter_stage==16 && !dialogue)start_dialogue(21,22,17);
            if(chapter_stage==17 && !dialogue){float dx=px-7.2f,dz=pz+8.8f;if(dx*dx+dz*dz<2.0f)start_dialogue(23,25,18);}
            if(chapter_stage>=13 && chapter_stage<16){
                /* La casa se desliza y cae mientras Kat intenta ponerla a salvo. */
                if(chapter_stage==15 && house_fall_progress<1.0f){
                    /* Kat puede frenar la caída acercándose y apuntando la gravedad hacia arriba. */
                    float hx=px-4.15f, hz=pz+2.72f;
                    bool helping=(hx*hx+hz*hz<11.5f && gravity && gravity_dir_pitch>0.25f);
                    house_resist=helping?1.0f:0.0f;
                    house_fall_progress+=helping?0.00042f:0.0016f;
                    if(house_fall_progress>=1.0f){
                        house_fall_progress=1.0f;
                        start_dialogue(19,20,16);
                    }
                }
                /* El hijo sigue a Kat a una distancia corta durante el regreso. */
                float tx=px-sinf(yaw)*0.95f, tz=pz+cosf(yaw)*0.95f;
                float fx=tx-child_x, fz=tz-child_z;
                float fd=sqrtf(fx*fx+fz*fz);
                if(fd>0.42f){float step=fminf(0.045f,fd-0.42f);child_x+=fx/fd*step;child_z+=fz/fd*step;}
                float ex=px-2.7f, ez=pz+1.8f;
                if(chapter_stage==13 && ex*ex+ez*ez<3.2f){
                    chapter_stage=14;
                    start_dialogue(17,18,15);
                }
            }
        }
        /* La mision de rescate reemplaza temporalmente los objetivos de prueba. */
        if(!title_screen && !cinematic && !paused && !dialogue){
            float previous_height=player_y;
            player_y+=vy;
            px+=vx;pz+=vz;
            if(player_y<0){if(previous_height>0.22f){landing_pose=1.0f;landing_dust=1.0f;}player_y=0;vy=0;}
            if(player_y>7.0f){player_y=7.0f;vy=0;}
            if(px < -9.0f){px=-9.0f;vx=0;} if(px > 9.0f){px=9.0f;vx=0;}
            if(pz < -11.0f){pz=-11.0f;vz=0;} if(pz > 6.0f){pz=6.0f;vz=0;}
            /* La camara acompana la altura de Kat sin saltos bruscos. */
            /* Seguimiento vertical estable: centra a Kat sin que la camara
               caiga hacia el suelo cuando vuelve a altura cero. */
            float camera_target=1.68f+player_y*0.36f-landing_pose*0.10f;
            camera_y+=(camera_target-camera_y)*0.16f;
            if(camera_y<1.55f)camera_y=1.55f;
            if(camera_y>4.6f)camera_y=4.6f;
            if(chapter_stage>=13){
                if(mission==0 && (fabsf(px)>2.2f || fabsf(pz)>2.2f))mission=1;
                if(mission==1 && gravity && player_y>1.5f)mission=2;
                if(mission==2 && pz < -7.2f)mission=3;
            }
        }
        /* Calcular seno/coseno de camara una vez por frame, no por vertice. */
        yaw_sin=sinf(yaw); yaw_cos=cosf(yaw);
        /* Render mono estable: el rasterizador por software no debe dibujar
           una segunda vista estereoscopica en cada frame. */
        gfxSet3D(false);
        draw_eye(GFX_LEFT,0.0f);
        draw_map();
        {u16 bw=0,bh=0;uint8_t *bf=gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,&bw,&bh);
         if(bf){bw=320;bh=240;
             /* Cabecera del mapa: estilo de interfaz de aventura. */
             map_rect(bf,bw,bh,0,0,bw,22,rgb(24,23,34));
             map_rect(bf,bw,bh,0,21,bw,2,rgb(218,192,153));
             draw_text_any(bf,bw,bh,12,7,"HEKSEVILLE",rgb(255,239,205),1,110);
             draw_text_any(bf,bw,bh,205,7,"MAPA",rgb(188,211,215),1,70);
             /* Objetivo y leyenda de controles, siempre visibles. */
             draw_text_any(bf,bw,bh,10,26,"OBJ:",rgb(255,225,183),1,28);
             const char *map_goal="EXPLORA LA PLAZA";
             if(chapter_stage==0)map_goal="EXPLORA EL BASURERO";
             else if(chapter_stage==1)map_goal="SIGUE A DUSTY";
             else if(chapter_stage==2)map_goal="SUBE LAS ESCALERAS";
             else if(chapter_stage<=5)map_goal="ENCUENTRA A AUJEAN";
             else if(chapter_stage<=8)map_goal="APRENDE LA GRAVEDAD";
             else if(chapter_stage<=11)map_goal="DETEN A LOS NEVI";
             else if(chapter_stage<=12)map_goal="RESCATA A EUGIE";
             else if(chapter_stage<=15)map_goal="VUELVE CON AUJEAN";
             else if(chapter_stage<=17)map_goal="BUSCA LA PUERTA";
             else map_goal="CAPITULO COMPLETADO";
             draw_text_any(bf,bw,bh,43,26,map_goal,rgb(255,245,224),1,260);
             map_rect(bf,bw,bh,8,220,304,16,rgb(24,23,34));
             const char *map_controls=chapter_stage<4?"PAD / CRUCETA: MOVER":
                                      chapter_stage<8?"PAD MOVER   B SALTAR":
                                      "PAD MOVER  B SALTAR  X GRAVEDAD";
             draw_text_any(bf,bw,bh,12,225,map_controls,rgb(220,205,180),1,205);
             draw_text_any(bf,bw,bh,226,225,dialogue?"A / TOCAR":"A ACCION",rgb(255,225,183),1,72);
             if(dialogue){
                 map_rect(bf,bw,bh,74,184,172,36,rgb(40,31,48));
                 map_rect(bf,bw,bh,76,186,168,32,rgb(179,126,87));
                 draw_text_any(bf,bw,bh,111,197,"SIGUIENTE",rgb(255,247,225),2,150);
             }else{
                 draw_text_any(bf,bw,bh,188,207,"TOCA PARA",rgb(220,205,180),1,65);
                 draw_text_any(bf,bw,bh,188,216,"DIRIGIR",rgb(220,205,180),1,65);
             }
         }}
        if(!paused && gem_pickup_flash>0){
            u16 pw=0,ph=0; uint8_t *pf=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,&pw,&ph);
            if(pf){pw=400;ph=240;
                int pulse=gem_pickup_flash>24?48-gem_pickup_flash:gem_pickup_flash;
                int radius=3+(pulse/4);
                map_disc(pf,pw,ph,328,28,radius+3,rgb(112,48,91));
                map_disc(pf,pw,ph,328,28,radius,rgb(255,139,198));
                map_disc(pf,pw,ph,328,28,2,rgb(255,242,250));
                map_rect(pf,pw,ph,246,45,142,22,rgb(38,27,45));
                draw_text_any(pf,pw,ph,254,52,"GEMA ROSA +1",rgb(255,190,220),1,130);
            }
        }
        if(paused){
            u16 tw=0,th=0; uint8_t *tf=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,&tw,&th);
            if(tf){tw=400;th=240;
                map_rect(tf,tw,th,0,0,tw,th,rgb(24,23,34));
                map_rect(tf,tw,th,0,0,tw,24,rgb(43,35,53));
                map_rect(tf,tw,th,0,23,tw,2,rgb(218,192,153));
                draw_text_any(tf,tw,th,16,7,"GRAVITY RUSH",rgb(255,239,205),2,180);
                if(pause_page==0){
                    const char *items[6]={"CONTINUAR","MISIONES","MAPA","AJUSTES","CONTROLES","VOLVER AL TITULO"};
                    draw_text_any(tf,tw,th,24,42,"MENU DE PAUSA",rgb(230,164,111),2,190);
                    for(int i=0;i<6;i++){
                        int yy=72+i*25;
                        if(i==pause_selection)map_rect(tf,tw,th,18,yy-4,220,21,rgb(82,61,72));
                        draw_text_any(tf,tw,th,30,yy,items[i],i==pause_selection?rgb(255,247,225):rgb(208,195,184),1,200);
                    }
                    draw_text_any(tf,tw,th,258,78,"A: ELEGIR",rgb(255,239,205),1,125);
                    draw_text_any(tf,tw,th,258,101,"B: VOLVER",rgb(220,205,180),1,125);
                    draw_text_any(tf,tw,th,258,140,"GUARDADO",rgb(230,164,111),1,120);
                    draw_text_any(tf,tw,th,258,157,"AL FINAL",rgb(230,164,111),1,120);
                    draw_text_any(tf,tw,th,258,185,save_exists?"HAY PARTIDA":"SIN PARTIDA",rgb(208,195,184),1,130);
                }else if(pause_page==1){
                    draw_text_any(tf,tw,th,24,48,"MISIONES",rgb(230,164,111),2,180);
                    const char *goal=chapter_stage<=2?"Explora la plaza":chapter_stage<=5?"Encuentra a Aujean":chapter_stage<=8?"Aprende a usar la gravedad":chapter_stage<=11?"Deten a los Nevi":chapter_stage<=13?"Rescata a Eugie":chapter_stage<=15?"Regresa con Aujean":chapter_stage<=17?"Busca la puerta misteriosa":"Capitulo 1 completado";
                    draw_text_any(tf,tw,th,28,94,"OBJETIVO ACTUAL:",rgb(255,239,205),1,220);
                    draw_text_any(tf,tw,th,28,119,goal,rgb(220,205,180),1,320);
                    draw_text_any(tf,tw,th,28,165,"CRISTALES:",rgb(255,239,205),1,120);
                    draw_text_any(tf,tw,th,145,165,crystal_count==3?"3 / 3":crystal_count==2?"2 / 3":crystal_count==1?"1 / 3":"0 / 3",rgb(220,205,180),1,90);
                    draw_text_any(tf,tw,th,28,207,"A o B: VOLVER",rgb(188,211,215),1,160);
                }else if(pause_page==2){
                    draw_text_any(tf,tw,th,24,48,"MAPA DE HEKSEVILLE",rgb(230,164,111),2,240);
                    draw_text_any(tf,tw,th,28,94,"PANTALLA INFERIOR",rgb(255,239,205),1,220);
                    draw_text_any(tf,tw,th,28,120,"Muestra tu posicion y el objetivo.",rgb(220,205,180),1,330);
                    draw_text_any(tf,tw,th,28,207,"A o B: VOLVER",rgb(188,211,215),1,160);
                }else if(pause_page==3){
                    draw_text_any(tf,tw,th,24,39,"AJUSTES",rgb(230,164,111),2,180);
                    const char *sens=camera_sensitivity==1?"BAJA":camera_sensitivity==2?"NORMAL":camera_sensitivity==3?"ALTA":"MAXIMA";
                    const char *dist=render_distance==8?"CORTA":render_distance==12?"MEDIA":"LEJANA";
                    const char *items[6]={"SENSIBILIDAD CAMARA","INVERTIR CAMARA","DISTANCIA DE DIBUJADO","SOMBRAS","VIENTO EN ROPA","SONIDOS DE PASOS"};
                    const char *values[6]={sens,invert_camera?"SI":"NO",dist,shadows_enabled?"SI":"NO",wind_enabled?"SI":"NO",footsteps_enabled?"SI":"NO"};
                    for(int i=0;i<6;i++){
                        int yy=70+i*24;
                        if(pause_selection==i)map_rect(tf,tw,th,18,yy-4,360,21,rgb(65,51,65));
                        draw_text_any(tf,tw,th,27,yy,items[i],rgb(255,239,205),1,250);
                        draw_text_any(tf,tw,th,300,yy,values[i],rgb(220,205,180),1,75);
                    }
                    draw_text_any(tf,tw,th,24,222,"L/R: CAMBIAR  A: ACTIVAR  B: VOLVER",rgb(188,211,215),1,350);
                }else{
                    draw_text_any(tf,tw,th,24,48,"CONTROLES",rgb(230,164,111),2,180);
                    draw_text_any(tf,tw,th,28,83,"CIRCLE PAD / CRUCETA: MOVER",rgb(255,239,205),1,330);
                    draw_text_any(tf,tw,th,28,108,"B: SALTAR",rgb(220,205,180),1,200);
                    draw_text_any(tf,tw,th,28,133,"X + PANTALLA TACTIL: GRAVEDAD",rgb(220,205,180),1,340);
                    draw_text_any(tf,tw,th,28,158,"L / R: GIRAR  L+ARR/ABA: INCLINAR",rgb(220,205,180),1,250);
                    draw_text_any(tf,tw,th,28,183,"A: ACCION / DIALOGO",rgb(220,205,180),1,250);
                    draw_text_any(tf,tw,th,28,207,"A o B: VOLVER",rgb(188,211,215),1,160);
                }
            }
            u16 bw2=0,bh2=0;uint8_t *bf2=gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,&bw2,&bh2);
            if(bf2){bw2=320;bh2=240;}
            if(bf2 && pause_page!=2){
                map_rect(bf2,bw2,bh2,0,0,bw2,bh2,rgb(24,23,34));
                map_rect(bf2,bw2,bh2,0,0,bw2,22,rgb(43,35,53));
                draw_text_any(bf2,bw2,bh2,12,7,"PAUSA",rgb(255,239,205),1,90);
                draw_text_any(bf2,bw2,bh2,18,58,pause_page==0?"USA ARRIBA Y ABAJO":pause_page==3?"AJUSTES DEL JUEGO":"INFORMACION",rgb(230,164,111),1,230);
                draw_text_any(bf2,bw2,bh2,18,91,"A: SELECCIONAR",rgb(220,205,180),1,180);
                draw_text_any(bf2,bw2,bh2,18,117,"B: VOLVER",rgb(220,205,180),1,150);
                draw_text_any(bf2,bw2,bh2,18,153,"CRISTALES ROSAS",rgb(255,190,220),1,220);
                for(int g=0;g<3;g++){
                    map_disc(bf2,bw2,bh2,26+g*18,178,5,g<crystal_count?rgb(255,139,198):rgb(82,67,82));
                    if(g<crystal_count)map_disc(bf2,bw2,bh2,26+g*18,178,2,rgb(255,242,250));
                }
                draw_text_any(bf2,bw2,bh2,91,174,crystal_count==3?"3 / 3":crystal_count==2?"2 / 3":crystal_count==1?"1 / 3":"0 / 3",rgb(255,225,239),1,70);
                draw_text_any(bf2,bw2,bh2,18,204,save_exists?"PARTIDA GUARDADA":"GUARDADO AL PROGRESAR",rgb(188,211,215),1,285);
            }else if(bf2){
                map_rect(bf2,bw2,bh2,0,0,bw2,22,rgb(43,35,53));
                draw_text_any(bf2,bw2,bh2,12,7,"MAPA - B PARA VOLVER",rgb(255,239,205),1,240);
            }
        }
        if(loading_frames>0){
            u16 lw=0,lh=0;uint8_t *lf=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,&lw,&lh);
            if(lf){lw=400;lh=240;map_rect(lf,lw,lh,0,0,lw,lh,rgb(20,22,39));
                for(int i=0;i<18;i++)map_disc(lf,lw,lh,(i*67+23)%400,(i*43+17)%190,1,rgb(205,190,190));
                map_rect(lf,lw,lh,0,188,400,52,rgb(43,35,53));
                map_disc(lf,lw,lh,214,132,25,rgb(235,184,83));
                map_rect(lf,lw,lh,198,147,32,53,rgb(39,31,49));
                map_disc(lf,lw,lh,250,160,12,rgb(65,55,91));
                map_disc(lf,lw,lh,250,155,8,rgb(43,38,64));
                draw_text_any(lf,lw,lh,22,24,"GRAVITY RUSH",rgb(255,230,190),2,260);
                draw_text_any(lf,lw,lh,22,205,"KAT Y DUSTY",rgb(255,210,220),1,160);
                draw_text_any(lf,lw,lh,280,215,"CARGANDO...",rgb(220,205,180),1,110);
            }
            loading_frames--;
        }
        if(title_screen){
            u16 tw=0,th=0;uint8_t *tf=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,&tw,&th);
            if(tf){tw=400;th=240;
                /* Portada nocturna sin inventar retratos pixelados de Kat o Dusty. */
                map_rect(tf,tw,th,0,0,tw,th,rgb(18,20,37));
                for(int i=0;i<28;i++){
                    int sx=(i*73+19)%(int)tw, sy=(i*41+13)%(int)(th*0.72f);
                    map_disc(tf,tw,th,sx,sy,1,rgb(190,180,165));
                }
                map_rect(tf,tw,th,0,(int)(th*0.70f),tw,(int)(th*0.30f),rgb(36,31,52));
                for(int x=0;x<(int)tw;x+=24){
                    int bh=18+(x*17%42);
                    map_rect(tf,tw,th,x,(int)(th*0.70f)-bh,18,bh,rgb(29,29,47));
                    map_rect(tf,tw,th,x+5,(int)(th*0.70f)-bh+7,3,3,rgb(184,145,111));
                }
                map_rect(tf,tw,th,(int)(tw*0.12f),(int)(th*0.08f),(int)(tw*0.76f),2,rgb(218,192,153));
                draw_text_any(tf,tw,th,(int)(tw*0.18f),(int)(th*0.10f),"GRAVITY RUSH",rgb(246,224,183),3,(int)(tw*0.64f));
                draw_text_any(tf,tw,th,(int)(tw*0.43f),(int)(th*0.59f),"3DS",rgb(230,164,111),2,(int)(tw*0.18f));
                draw_text_any(tf,tw,th,(int)(tw*0.20f),(int)(th*0.89f),"UNA AVENTURA DE GRAVEDAD",rgb(220,207,190),1,(int)(tw*0.60f));
                map_rect(tf,tw,th,(int)(tw*0.12f),(int)(th*0.95f),(int)(tw*0.76f),2,rgb(218,192,153));
            }
            u16 bw=0,bh=0;uint8_t *bf=gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,&bw,&bh);
            if(bf){bw=320;bh=240;
                map_rect(bf,bw,bh,0,0,bw,bh,rgb(20,22,36));
                map_rect(bf,bw,bh,0,0,bw,(int)(bh*0.13f),rgb(43,35,53));
                draw_text_any(bf,bw,bh,(int)(bw*0.06f),(int)(bh*0.035f),"SELECCION DE PARTIDA",rgb(246,224,183),1,(int)(bw*0.88f));
                for(int i=0;i<3;i++){
                    int yy=(int)(bh*(0.19f+(float)i*0.245f));
                    int cardh=(int)(bh*0.205f);
                    if(i==selected_slot){
                        map_rect(bf,bw,bh,6,yy-3,bw-12,cardh+6,rgb(111,83,79));
                        map_rect(bf,bw,bh,9,yy,bw-18,cardh,rgb(48,42,57));
                        map_rect(bf,bw,bh,9,yy,3,cardh,rgb(235,190,126));
                    }else{
                        map_rect(bf,bw,bh,9,yy,bw-18,cardh,rgb(31,33,49));
                        map_rect(bf,bw,bh,9,yy,bw-18,1,rgb(91,83,83));
                    }
                    char slotlabel[24];
                    snprintf(slotlabel,sizeof(slotlabel),"ESPACIO %d",i+1);
                    draw_text_any(bf,bw,bh,(int)(bw*0.09f),yy+(int)(cardh*0.16f),slotlabel,
                                  i==selected_slot?rgb(255,224,177):rgb(220,207,190),1,(int)(bw*0.42f));
                    draw_text_any(bf,bw,bh,(int)(bw*0.09f),yy+(int)(cardh*0.57f),
                                  slot_exists[i]?"PARTIDA GUARDADA":"NUEVA PARTIDA",
                                  slot_exists[i]?rgb(177,218,207):rgb(184,178,174),1,(int)(bw*0.60f));
                    draw_text_any(bf,bw,bh,(int)(bw*0.70f),yy+(int)(cardh*0.34f),
                                  slot_exists[i]?"CONTINUAR":"INICIAR",
                                  rgb(246,224,183),1,(int)(bw*0.24f));
                }
                map_rect(bf,bw,bh,6,(int)(bh*0.965f),bw-12,1,rgb(116,96,91));
                draw_text_any(bf,bw,bh,(int)(bw*0.05f),(int)(bh*0.925f),"ARRIBA/ABAJO: ELEGIR   A: ABRIR",
                              rgb(206,194,184),1,(int)(bw*0.90f));
            }
        }
        if(save_notice>0)save_notice--; else if(save_notice<0)save_notice++;
        if(gem_pickup_flash>0)gem_pickup_flash--;
        gfxFlushBuffers();gfxSwapBuffers();gspWaitForVBlank();
    }
    if(audio_ready)ndspExit();
    gfxExit();return 0;
}