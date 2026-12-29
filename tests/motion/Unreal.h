// The few Unreal types that PrimalMotion.cpp, PrimalPose.cpp, PrimalForest.cpp
// and RunChecks() use, so that the animation compiles and runs without the
// engine. Conventions follow Core/Math: left handed, Z up, centimetres.
#pragma once
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

using int32=int32_t; using int64=int64_t; using uint8=uint8_t; using uint32=uint32_t; using TCHAR=char;
#define TEXT(x) x
inline FILE* LogFile=stdout; // films own stdout and move this
#define PI (3.1415926535897932)
#define UE_SMALL_NUMBER (1.e-8)
#define INDEX_NONE (-1)
#define UPROPERTY(...)
#define UCLASS(...)
#define USTRUCT(...)
#define GENERATED_BODY()
#define UE_ARRAY_COUNT(a) (sizeof(a)/sizeof((a)[0]))
#define check(x) do { if (!(x)) { std::fprintf(stderr,"check failed: %s line %d\n",#x,__LINE__); std::abort(); } } while(0)
#define UE_LOG(Category,Level,Format,...) std::fprintf(LogFile,Format "\n",##__VA_ARGS__)

struct FMath
{
    template<class V,class U> static V CubicInterp(const V& P0,const V& T0,const V& P1,const V& T1,U A)
    {
        const double A2=double(A)*A,A3=A2*A;
        return P0*(2*A3-3*A2+1)+T0*(A3-2*A2+A)+T1*(A3-A2)+P1*(3*A2-2*A3);
    }
    template<class A,class B> static auto Max(A a,B b){ using T=std::common_type_t<A,B>; return T(a)>T(b)?T(a):T(b); }
    template<class A,class B> static auto Min(A a,B b){ using T=std::common_type_t<A,B>; return T(a)<T(b)?T(a):T(b); }
    template<class A,class B,class C> static auto Max3(A a,B b,C c){ return Max(Max(a,b),c); }
    template<class A,class B,class C> static auto Min3(A a,B b,C c){ return Min(Min(a,b),c); }
    template<class A,class B,class C> static auto Clamp(A x,B a,C b){ return Max(Min(x,b),a); }
    template<class T> static T Abs(T x){ return x<0?-x:x; }
    template<class T> static T Square(T x){ return x*x; }
    template<class T> static T Sign(T x){ return x>0?T(1):x<0?T(-1):T(0); }
    template<class T,class U> static T Lerp(const T& a,const T& b,U t){ return T(a+(b-a)*t); }
    static double Lerp(double a,double b,double t){ return a+(b-a)*t; }
    static double Exp(double x){ return std::exp(x); }
    static double Exp2(double x){ return std::exp2(x); }
    static double Sin(double x){ return std::sin(x); }
    static double Cos(double x){ return std::cos(x); }
    static double Atan(double x){ return std::atan(x); }
    static double Atan2(double y,double x){ return std::atan2(y,x); }
    static double Acos(double x){ return std::acos(Clamp(x,-1.,1.)); }
    static double Asin(double x){ return std::asin(Clamp(x,-1.,1.)); }
    static double Sqrt(double x){ return std::sqrt(x); }
    static double Pow(double x,double y){ return std::pow(x,y); }
    static double Fmod(double x,double y){ return std::fmod(x,y); }
    static double Frac(double x){ return x-std::floor(x); }
    static double FloorToDouble(double x){ return std::floor(x); }
    static int FloorToInt(double x){ return int(std::floor(x)); }
    static int CeilToInt(double x){ return int(std::ceil(x)); }
    static int RoundToInt(double x){ return int(std::floor(x+.5)); }
    static double RadiansToDegrees(double x){ return x*180/PI; }
    static double DegreesToRadians(double x){ return x*PI/180; }
    static double UnwindDegrees(double x){ while (x>180) x-=360; while (x<-180) x+=360; return x; }
    static double UnwindRadians(double x){ while (x>M_PI) x-=2*M_PI; while (x<-M_PI) x+=2*M_PI; return x; }
    static double FindDeltaAngleDegrees(double a,double b){ return UnwindDegrees(b-a); }
    static double SmoothStep(double a,double b,double x)
    {
        if (x<a) return 0; if (x>=b) return 1;
        const double t=(x-a)/(b-a); return t*t*(3-2*t);
    }
};

struct FRotator;
template<class T> struct TVec
{
    T X,Y,Z;
    TVec():X(0),Y(0),Z(0){}
    explicit TVec(T v):X(v),Y(v),Z(v){}
    TVec(T x,T y,T z):X(x),Y(y),Z(z){}
    template<class U> explicit TVec(const TVec<U>& v):X(T(v.X)),Y(T(v.Y)),Z(T(v.Z)){}
    TVec operator+(const TVec& b) const { return {X+b.X,Y+b.Y,Z+b.Z}; }
    TVec operator-(const TVec& b) const { return {X-b.X,Y-b.Y,Z-b.Z}; }
    TVec operator*(const TVec& b) const { return {X*b.X,Y*b.Y,Z*b.Z}; }
    TVec operator-() const { return {-X,-Y,-Z}; }
    TVec operator*(double s) const { return {T(X*s),T(Y*s),T(Z*s)}; }
    TVec operator/(double s) const { return {T(X/s),T(Y/s),T(Z/s)}; }
    friend TVec operator*(double s,const TVec& v){ return v*s; }
    TVec& operator+=(const TVec& b){ return *this=*this+b; }
    TVec& operator-=(const TVec& b){ return *this=*this-b; }
    TVec& operator*=(double s){ return *this=*this*s; }
    TVec& operator/=(double s){ return *this=*this/s; }
    T operator|(const TVec& b) const { return X*b.X+Y*b.Y+Z*b.Z; }
    TVec operator^(const TVec& b) const { return {Y*b.Z-Z*b.Y,Z*b.X-X*b.Z,X*b.Y-Y*b.X}; }
    static TVec CrossProduct(const TVec& a,const TVec& b){ return a^b; }
    static T DotProduct(const TVec& a,const TVec& b){ return a|b; }
    double SizeSquared() const { return *this|*this; }
    double Size() const { return std::sqrt(SizeSquared()); }
    double SizeSquared2D() const { return X*X+Y*Y; }
    double Size2D() const { return std::sqrt(SizeSquared2D()); }
    bool IsZero() const { return X==0&&Y==0&&Z==0; }
    TVec GetAbs() const { return {std::abs(X),std::abs(Y),std::abs(Z)}; }
    T GetMax() const { return std::max(X,std::max(Y,Z)); }
    TVec GetSafeNormal(double Tol=UE_SMALL_NUMBER,const TVec& R=TVec()) const
    {
        const double S=SizeSquared(); return S<Tol?R:*this/std::sqrt(S);
    }
    TVec GetSafeNormal2D(double Tol=UE_SMALL_NUMBER) const { return TVec(X,Y,0).GetSafeNormal(Tol); }
    TVec GetClampedToMaxSize(double M) const { const double S=Size(); return S>M?*this*(M/S):*this; }
    TVec RotateAngleAxis(double Deg,const TVec& A) const
    {
        const double S=std::sin(Deg*PI/180),C=std::cos(Deg*PI/180);
        return *this*C+(A^*this)*S+A*((A|*this)*(1-C));
    }
    bool Equals(const TVec& b,double Tol=1e-4) const { return std::abs(X-b.X)<=Tol&&std::abs(Y-b.Y)<=Tol&&std::abs(Z-b.Z)<=Tol; }
    static double Distance(const TVec& a,const TVec& b){ return (a-b).Size(); }
    static double Dist2D(const TVec& a,const TVec& b){ return (a-b).Size2D(); }
    static TVec VectorPlaneProject(const TVec& v,const TVec& n){ return v-n*(v|n); }
    FRotator Rotation() const;
    static const TVec ZeroVector,OneVector,UpVector,ForwardVector,RightVector;
};
template<class T> inline const TVec<T> TVec<T>::ZeroVector(0,0,0);
template<class T> inline const TVec<T> TVec<T>::OneVector(1,1,1);
template<class T> inline const TVec<T> TVec<T>::UpVector(0,0,1);
template<class T> inline const TVec<T> TVec<T>::ForwardVector(1,0,0);
template<class T> inline const TVec<T> TVec<T>::RightVector(0,1,0);
using FVector=TVec<double>; using FVector3f=TVec<float>;

struct FVector2D
{
    double X=0,Y=0;
    FVector2D(){} FVector2D(double x,double y):X(x),Y(y){}
    FVector2D operator+(FVector2D b) const { return {X+b.X,Y+b.Y}; }
    FVector2D operator-(FVector2D b) const { return {X-b.X,Y-b.Y}; }
    FVector2D operator*(double s) const { return {X*s,Y*s}; }
    FVector2D operator/(double s) const { return {X/s,Y/s}; }
    FVector2D& operator+=(FVector2D b){ X+=b.X; Y+=b.Y; return *this; }
    double operator|(FVector2D b) const { return X*b.X+Y*b.Y; }
    double Size() const { return std::sqrt(X*X+Y*Y); }
    static const FVector2D ZeroVector;
};
inline const FVector2D FVector2D::ZeroVector;
struct FVector2f { float X=0,Y=0; };
struct FVector4 { double X,Y,Z,W; FVector4(double x=0,double y=0,double z=0,double w=0):X(x),Y(y),Z(z),W(w){} };
struct FIntPoint
{
    int X=0,Y=0; FIntPoint(){} FIntPoint(int x,int y):X(x),Y(y){}
    static const FIntPoint ZeroValue;
    bool operator==(const FIntPoint& b) const { return X==b.X&&Y==b.Y; }
    bool operator!=(const FIntPoint& b) const { return !(*this==b); }
    bool operator<(const FIntPoint& b) const { return X<b.X||(X==b.X&&Y<b.Y); }
    FIntPoint operator+(const FIntPoint& b) const { return {X+b.X,Y+b.Y}; }
};

inline const FIntPoint FIntPoint::ZeroValue;
enum EForceInit { ForceInit };
struct FBox2D { FBox2D(){} explicit FBox2D(EForceInit){} };
template<class T> struct TSharedPtr { T* Object=nullptr; };
namespace EEndPlayReason { enum Type { Quit }; }
using FVector4f=FVector4;

struct FQuat
{
    double X=0,Y=0,Z=0,W=1;
    FQuat(){} FQuat(double x,double y,double z,double w):X(x),Y(y),Z(z),W(w){}
    FQuat(FVector A,double R){ const double S=std::sin(R/2); X=S*A.X;Y=S*A.Y;Z=S*A.Z;W=std::cos(R/2); }
    FQuat operator*(const FQuat& b) const
    {
        return {W*b.X+X*b.W+Y*b.Z-Z*b.Y, W*b.Y-X*b.Z+Y*b.W+Z*b.X, W*b.Z+X*b.Y-Y*b.X+Z*b.W, W*b.W-X*b.X-Y*b.Y-Z*b.Z};
    }
    FQuat Inverse() const { return {-X,-Y,-Z,W}; }
    double operator|(const FQuat& b) const { return X*b.X+Y*b.Y+Z*b.Z+W*b.W; }
    FQuat GetNormalized() const { const double S=std::sqrt(*this|*this); return S<1e-8?FQuat():FQuat(X/S,Y/S,Z/S,W/S); }
    FVector RotateVector(FVector v) const { const FVector q(X,Y,Z),t=(q^v)*2; return v+t*W+(q^t); }
    FVector UnrotateVector(FVector v) const { return Inverse().RotateVector(v); }
    double AngularDistance(const FQuat& b) const { const double d=*this|b; return std::acos(FMath::Clamp(2*d*d-1,-1.,1.)); }
    static FQuat Slerp(const FQuat& a,const FQuat& b,double t)
    {
        const double Raw=a|b,Cos=std::abs(Raw); double s0=1-t,s1=t;
        if (Cos<.9999){ const double O=std::acos(Cos),I=1/std::sin(O); s0=std::sin((1-t)*O)*I; s1=std::sin(t*O)*I; }
        if (Raw<0) s1=-s1;
        return FQuat(s0*a.X+s1*b.X,s0*a.Y+s1*b.Y,s0*a.Z+s1*b.Z,s0*a.W+s1*b.W).GetNormalized();
    }
    static FQuat FindBetweenNormals(const FVector& a,const FVector& b)
    {
        const double W=1+(a|b); if (W>=1e-6){ const FVector c=a^b; return FQuat(c.X,c.Y,c.Z,W).GetNormalized(); }
        return std::abs(a.X)>std::abs(a.Y)?FQuat(-a.Z,0,a.X,0).GetNormalized():FQuat(0,-a.Z,a.Y,0).GetNormalized();
    }
    static const FQuat Identity;
};
inline const FQuat FQuat::Identity;

struct FMatrix
{
    FVector R[4];
    FMatrix(){} FMatrix(FVector x,FVector y,FVector z,FVector w):R{x,y,z,w}{}
    FQuat ToQuat() const
    {
        const FVector &a=R[0],&b=R[1],&c=R[2]; const double t=a.X+b.Y+c.Z; FQuat q;
        if (t>0){ const double s=std::sqrt(t+1)*2; q=FQuat((b.Z-c.Y)/s,(c.X-a.Z)/s,(a.Y-b.X)/s,s/4); }
        else if (a.X>b.Y&&a.X>c.Z){ const double s=std::sqrt(1+a.X-b.Y-c.Z)*2; q=FQuat(s/4,(a.Y+b.X)/s,(c.X+a.Z)/s,(b.Z-c.Y)/s); }
        else if (b.Y>c.Z){ const double s=std::sqrt(1+b.Y-a.X-c.Z)*2; q=FQuat((a.Y+b.X)/s,s/4,(b.Z+c.Y)/s,(c.X-a.Z)/s); }
        else { const double s=std::sqrt(1+c.Z-a.X-b.Y)*2; q=FQuat((c.X+a.Z)/s,(b.Z+c.Y)/s,s/4,(a.Y-b.X)/s); }
        return q.GetNormalized();
    }
};
struct FRotationMatrix
{
    static FMatrix MakeFromXY(FVector x,FVector y){ x=x.GetSafeNormal(); const FVector z=(x^y.GetSafeNormal()).GetSafeNormal(); return {x,z^x,z,{}}; }
    static FMatrix MakeFromXZ(FVector x,FVector z){ x=x.GetSafeNormal(); const FVector y=(z.GetSafeNormal()^x).GetSafeNormal(); return {x,y,x^y,{}}; }
};
struct FRotator
{
    double Pitch=0,Yaw=0,Roll=0;
    FRotator(){} FRotator(double p,double y,double r):Pitch(p),Yaw(y),Roll(r){}
    FVector Vector() const { const double p=Pitch*PI/180,y=Yaw*PI/180; return {std::cos(p)*std::cos(y),std::cos(p)*std::sin(y),std::sin(p)}; }
    FQuat Quaternion() const { return FQuat(FVector::UpVector,Yaw*PI/180)*FQuat(FVector::RightVector,-Pitch*PI/180)*FQuat(FVector::ForwardVector,-Roll*PI/180); }
    FVector RotateVector(FVector v) const { return Quaternion().RotateVector(v); }
};
template<class T> FRotator TVec<T>::Rotation() const { return FRotator(std::atan2(Z,std::sqrt(X*X+Y*Y))*180/PI,std::atan2(Y,X)*180/PI,0); }

struct FTransform
{
    FQuat Q; FVector P,S=FVector(1,1,1);
    FTransform(){} explicit FTransform(FQuat q,FVector p=FVector(),FVector s=FVector(1,1,1)):Q(q),P(p),S(s){}
    explicit FTransform(FVector p):P(p){}
    explicit FTransform(const FMatrix& m)
    {
        FVector x=m.R[0],y=m.R[1],z=m.R[2]; S=FVector(x.Size(),y.Size(),z.Size());
        if (((x^y)|z)<0) { S.X=-S.X; }
        Q=FMatrix(x/S.X,y/S.Y,z/S.Z,{}).ToQuat(); P=m.R[3];
    }
    FVector TransformPosition(FVector v) const { return Q.RotateVector(S*v)+P; }
    FVector TransformVector(FVector v) const { return Q.RotateVector(S*v); }
    FVector TransformVectorNoScale(FVector v) const { return Q.RotateVector(v); }
    FVector InverseTransformVectorNoScale(FVector v) const { return Q.UnrotateVector(v); }
    FVector InverseTransformPosition(FVector v) const { const FVector r=Q.UnrotateVector(v-P); return {r.X/S.X,r.Y/S.Y,r.Z/S.Z}; }
    FQuat InverseTransformRotation(FQuat q) const { return Q.Inverse()*q; }
    FQuat TransformRotation(FQuat q) const { return Q*q; }
    FTransform operator*(const FTransform& b) const { return FTransform(b.Q*Q,b.Q.RotateVector(b.S*P)+b.P,S*b.S); }
    FTransform GetRelativeTransform(const FTransform& b) const { return FTransform(b.Q.Inverse()*Q,b.InverseTransformPosition(P),FVector(S.X/b.S.X,S.Y/b.S.Y,S.Z/b.S.Z)); }
    FQuat GetRotation() const { return Q; } FVector GetLocation() const { return P; } FVector GetTranslation() const { return P; }
    FVector GetScale3D() const { return S; } void AddToTranslation(FVector d){ P+=d; }
    void SetLocation(FVector p){ P=p; } void SetRotation(FQuat q){ Q=q; }
    bool IsValid() const { return std::isfinite(P.X+P.Y+P.Z+Q.X+Q.Y+Q.Z+Q.W) && std::abs((Q|Q)-1)<.01; }
    static const FTransform Identity;
};
inline const FTransform FTransform::Identity;

struct FString : std::string
{
    using std::string::string; FString(){} FString(const std::string& s):std::string(s){} FString(const char* s):std::string(s){}
    const char* operator*() const { return c_str(); }
    friend FString operator+(const FString& a,const char* b){ return FString((const std::string&)a+std::string(b)); }
    bool EndsWith(const char* s) const { const size_t n=strlen(s); return size()>=n && compare(size()-n,n,s)==0; }
    bool StartsWith(const char* s) const { return rfind(s,0)==0; }
    bool Contains(const char* s) const { return find(s)!=npos; }
};
struct FName : std::string
{
    FName(){} FName(const char* s):std::string(s){} FName(const std::string& s):std::string(s){}
    FString ToString() const { return FString(*(const std::string*)this); }
};
template<class T> struct TArray : std::vector<T>
{
    using B=std::vector<T>; using B::B;
    int Num() const { return int(B::size()); }
    int Add(const T& v){ B::push_back(v); return Num()-1; }
    int AddDefaulted(){ B::emplace_back(); return Num()-1; }
    T& AddDefaulted_GetRef(){ B::emplace_back(); return B::back(); }
    int AddUnique(const T& v){ for (int i=0;i<Num();++i) if ((*this)[i]==v) return i; return Add(v); }
    void Append(const TArray& o){ B::insert(B::end(),o.begin(),o.end()); }
    void Reset(){ B::clear(); } void Empty(){ B::clear(); } bool IsEmpty() const { return B::empty(); }
    void Init(const T& v,int n){ B::assign(n,v); } void SetNum(int n){ B::resize(n); }
    bool IsValidIndex(int i) const { return i>=0&&i<Num(); }
    void Sort(){ std::sort(B::begin(),B::end()); }
    T& Last(){ return B::back(); } const T& Last() const { return B::back(); }
    template<class F> bool ContainsByPredicate(F f) const { for (auto& v:*this) if (f(v)) return true; return false; }
};
template<class K,class V> struct TPair { K Key; V Value; };
template<class K,class V> struct TMap
{
    std::vector<TPair<K,V>> Items; std::map<K,int> At;
    void Reset(){ Items.clear(); At.clear(); } int Num() const { return int(Items.size()); }
    V& FindOrAdd(const K& k){ auto i=At.find(k); if (i!=At.end()) return Items[i->second].Value; At[k]=int(Items.size()); Items.push_back({k,V()}); return Items.back().Value; }
    void Add(const K& k,const V& v){ FindOrAdd(k)=v; }
    const V* Find(const K& k) const { auto i=At.find(k); return i==At.end()?nullptr:&Items[i->second].Value; }
    V* Find(const K& k){ auto i=At.find(k); return i==At.end()?nullptr:&Items[i->second].Value; }
    const V& FindChecked(const K& k) const { auto* v=Find(k); if (!v){ std::fprintf(stderr,"missing key\n"); std::abort(); } return *v; }
    bool Contains(const K& k) const { return Find(k)!=nullptr; }
    auto begin() const { return Items.begin(); } auto end() const { return Items.end(); }
};
template<class T> using TObjectPtr=T*;

struct FKey {}; class UInputComponent {}; class AController {};
struct FReferenceSkeleton
{
    TArray<FName> Names; TArray<int32> Parents; TArray<FTransform> Rest;
    int GetNum() const { return Names.Num(); } int GetParentIndex(int i) const { return Parents[i]; }
    FName GetBoneName(int i) const { return Names[i]; } const TArray<FTransform>& GetRefBonePose() const { return Rest; }
};
struct USkeletalMeshSocket { FName SocketName,BoneName; FVector RelativeLocation; };
class USkeletalMesh
{
public:
    FReferenceSkeleton Ref; TArray<USkeletalMeshSocket*> Sockets; FString Name;
    const FReferenceSkeleton& GetRefSkeleton() const { return Ref; }
    const TArray<USkeletalMeshSocket*>& GetMeshOnlySocketList() const { return Sockets; }
    FString GetName() const { return Name; }
};
namespace EBoneSpaces { enum Type { ComponentSpace }; }
class UPoseableMeshComponent
{
public:
    TArray<FTransform> BoneSpaceTransforms; USkeletalMesh* Asset=nullptr;
    void MarkRefreshTransformDirty(){}
    void SetSkinnedAssetAndUpdate(USkeletalMesh* m){ Asset=m; BoneSpaceTransforms=m->Ref.Rest; }
    USkeletalMesh* GetSkinnedAsset() const { return Asset; }
    void SetCustomPrimitiveDataFloat(int,float){} void SetCustomPrimitiveDataVector3(int,FVector){}
    FTransform GetBoneTransformByName(FName n,EBoneSpaces::Type) const
    {
        int i=0; while (Asset->Ref.Names[i]!=n) ++i;
        FTransform t=BoneSpaceTransforms[i];
        for (i=Asset->Ref.Parents[i];i>=0;i=Asset->Ref.Parents[i]) t=t*BoneSpaceTransforms[i];
        return t;
    }
};
class UCameraComponent { public: FVector At; FVector GetComponentLocation() const { return At; } };
class URectLightComponent {}; class UPointLightComponent {}; class UMaterialParameterCollection {};
class UStaticMeshComponent {}; class UMaterialInterface {}; class UMaterialInstanceDynamic {}; class UWorld {};
class AActor
{
public:
    virtual ~AActor(){} FTransform ActorPose; AController* Controller=nullptr;
    const FTransform& GetActorTransform() const { return ActorPose; } FQuat GetActorQuat() const { return ActorPose.Q; }
    FVector GetActorForwardVector() const { return ActorPose.Q.RotateVector(FVector::ForwardVector); }
    void SetActorLocationAndRotation(FVector p,FRotator r){ ActorPose.P=p; ActorPose.Q=r.Quaternion(); }
    void SetActorScale3D(FVector s){ ActorPose.S=s; }
    virtual void CalcCamera(float,struct FMinimalViewInfo&){}
    virtual void BeginPlay(){} virtual void Tick(float){} virtual void EndPlay(const EEndPlayReason::Type){}
};
class APawn : public AActor { public: virtual void SetupPlayerInputComponent(UInputComponent*){} };
class AGameModeBase : public AActor {}; class AHUD : public AActor { public: virtual void DrawHUD(){} };
