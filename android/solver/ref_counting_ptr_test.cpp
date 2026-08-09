#include "PointColDetector.h"
#include "RefCountingObject.h"
#include "RefCountingObjectPtr.h"

#include <cstdio>

namespace {

bool counted_object_destroyed = false;

struct CountedObject : public RefCountingObject<CountedObject>
{
    ~CountedObject() override { counted_object_destroyed = true; }
};

struct TestObject
{
    void AddRef() { ++references; ++add_calls; }
    void Release() { --references; ++release_calls; }

    int references = 0;
    int add_calls = 0;
    int release_calls = 0;
};

int Fail(const char* message)
{
    std::fprintf(stderr, "reference-pointer contract failed: %s\n", message);
    return 1;
}

} // namespace

bool RoR::RefCountingObjectIsMainThread()
{
    return true;
}

int main()
{
    CountedObject* counted = new CountedObject();
    counted->AddRef();
    if (counted->m_refcount != 1)
        return Fail("reference-counting base must acquire one reference");
    counted->Release();
    if (!counted_object_destroyed)
        return Fail("reference-counting base must delete at zero references");

    // Compiling this exact public member signature proves PointColDetector's
    // header no longer needs OGRE, Application, or AngelScript declarations.
    void (RoR::PointColDetector::*query)(const RoR::Vec3&, const RoR::Vec3&,
        const RoR::Vec3&, const float) = &RoR::PointColDetector::query;
    if (query == nullptr)
        return Fail("PointColDetector query signature is unavailable");

    TestObject first_object;
    TestObject second_object;

    {
        RefCountingObjectPtr<TestObject> first(&first_object);
        if (first_object.references != 1 || first_object.add_calls != 1)
            return Fail("raw construction must acquire exactly one reference");

        RefCountingObjectPtr<TestObject> copy(first);
        if (first_object.references != 2 || copy.GetRef() != &first_object)
            return Fail("copy construction must acquire the same object");

        RefCountingObjectPtr<TestObject> assigned;
        assigned = copy;
        if (first_object.references != 3 || assigned != &first_object)
            return Fail("copy assignment must acquire the same object");

        assigned = assigned;
        if (first_object.references != 3)
            return Fail("self-assignment must not alter the reference count");

        RefCountingObjectPtr<TestObject> second(&second_object);
        assigned = second;
        if (first_object.references != 2 || second_object.references != 2)
            return Fail("replacement assignment must release old and acquire new");

        second = RefCountingObjectPtr<TestObject>();
        if (second_object.references != 1 || second != nullptr)
            return Fail("null assignment must release its held reference");
    }

    if (first_object.references != 0 || second_object.references != 0)
        return Fail("destruction must release every held reference");
    if (first_object.add_calls != first_object.release_calls ||
        second_object.add_calls != second_object.release_calls)
        return Fail("AddRef and Release calls must balance");

    return 0;
}
