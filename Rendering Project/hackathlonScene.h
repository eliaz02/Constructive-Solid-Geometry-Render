#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <vector>
#include <string>
#include <iostream>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <cctype>
#include <cstdlib>
#include <memory>
#include <iomanip>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

// ==========================================
// 1. Data Structures (Tree Based)
// ==========================================

struct Primitive {
    glm::mat4 matrix;
    glm::vec4 color;
    int type;
};

// A Node in the Scene Graph Tree
struct SceneNode {
    int id; // The value from the "nodes" list (e.g. -3, 0, 1)
    int index; // The index in the original list

    SceneNode* parent = nullptr;
    std::vector<SceneNode*> children;

    // Geometry attached specifically to this node
    std::vector<Primitive> meshes;

    // Helper to check if this is a root
    bool isRoot() const { return parent == nullptr; }
};

// Intermediate Struct for Raw JSON Data
struct RawSceneData {
    std::vector<Primitive> primitives; // Temp storage
    std::vector<int> prim_node_ids;    // Maps prim index -> node index
    std::vector<int> nodes;
    std::vector<int> parents;
    std::vector<std::vector<int>> children;
};

// ==========================================
// 2. The Parser (Raw JSON -> Intermediate)
// ==========================================

class OpenScadJsonParser {
private:
    const char* cur;

    void skipWhitespace() { while (*cur && std::isspace(static_cast<unsigned char>(*cur))) cur++; }

    bool expect(char c) {
        skipWhitespace();
        if (*cur == c) { cur++; return true; }
        return false;
    }

    bool consume(const std::string& str) {
        skipWhitespace();
        const char* start = cur;
        for (char c : str) {
            if (*cur != c) { cur = start; return false; }
            cur++;
        }
        return true;
    }

    float parseFloat() {
        skipWhitespace();
        char* end;
        float val = std::strtof(cur, &end);
        if (cur == end) throw std::runtime_error("Expected number");
        cur = end;
        return val;
    }

    int parseInt() { return static_cast<int>(parseFloat()); }

    std::string parseKey() {
        skipWhitespace();
        if (!expect('"')) throw std::runtime_error("Expected string start \"");
        std::string res;
        while (*cur && *cur != '"') { res += *cur; cur++; }
        expect('"');
        return res;
    }

    glm::vec4 parseVec4() {
        glm::vec4 v;
        skipWhitespace(); expect('[');
        for (int i = 0; i < 4; ++i) {
            v[i] = parseFloat();
            skipWhitespace();
            if (i < 3) expect(',');
        }
        expect(']');
        return v;
    }

    glm::mat4 parseMat4() {
        glm::mat4 m(1.0f);
        skipWhitespace(); expect('[');
        for (int row = 0; row < 4; ++row) {
            skipWhitespace(); expect('[');
            for (int col = 0; col < 4; ++col) {
                // JSON is Row-Major usually, GLM is Col-Major
                // We read m[col][row]
                m[col][row] = parseFloat();
                skipWhitespace();
                if (col < 3) expect(',');
            }
            expect(']');
            skipWhitespace();
            if (row < 3) expect(',');
        }
        expect(']');
        return m;
    }

    void parsePrimitive(RawSceneData& data) {
        Primitive p;
        int targetNodeId = -1;

        // Defaults
        p.type = 0;
        p.matrix = glm::mat4(1.0f);
        p.color = glm::vec4(1.0f);

        skipWhitespace(); expect('{');

        while (true) {
            skipWhitespace();
            if (*cur == '}') { cur++; break; }

            std::string key = parseKey();
            skipWhitespace(); expect(':');

            if (key == "matrix") p.matrix = parseMat4();
            else if (key == "color") p.color = parseVec4();
            else if (key == "type") p.type = parseInt();
            else if (key == "id_node") targetNodeId = parseInt();
            else parseFloat(); // Skip unknown numbers

            skipWhitespace();
            if (*cur == ',') cur++;
        }

        data.primitives.push_back(p);
        data.prim_node_ids.push_back(targetNodeId);
    }

public:
    RawSceneData parse(const std::string& json) {
        cur = json.c_str();
        RawSceneData data;

        skipWhitespace();
        if (!expect('{')) throw std::runtime_error("Invalid JSON start");

        while (true) {
            skipWhitespace();
            if (*cur == '}') break;

            std::string key = parseKey();
            skipWhitespace(); expect(':');

            if (key == "primitives") {
                skipWhitespace(); expect('[');
                while (true) {
                    skipWhitespace();
                    if (*cur == ']') { cur++; break; }
                    parsePrimitive(data);
                    skipWhitespace();
                    if (*cur == ',') cur++;
                }
            }
            else if (key == "nodes" || key == "parent") {
                std::vector<int>& target = (key == "nodes") ? data.nodes : data.parents;
                skipWhitespace(); expect('[');
                while (true) {
                    skipWhitespace();
                    if (*cur == ']') { cur++; break; }
                    target.push_back(parseInt());
                    skipWhitespace();
                    if (*cur == ',') cur++;
                }
            }
            else if (key == "children") {
                skipWhitespace(); expect('[');
                while (true) {
                    skipWhitespace();
                    if (*cur == ']') { cur++; break; }

                    std::vector<int> childList;
                    if (consume("null")) {
                        // null is empty list 
                    }
                    else {
                        // Expect array [a, b]
                        skipWhitespace(); expect('[');
                        while (true) {
                            skipWhitespace();
                            if (*cur == ']') { cur++; break; }
                            childList.push_back(parseInt());
                            skipWhitespace();
                            if (*cur == ',') cur++;
                        }
                    }
                    data.children.push_back(childList);
                    skipWhitespace();
                    if (*cur == ',') cur++;
                }
            }
            // Skip trailing commas or fields
            skipWhitespace(); if (*cur == ',') cur++;
        }
        return data;
    }
};

// ==========================================
// 3. The Scene Manager (Logic & Tree Building)
// ==========================================

class hackathlonScene {
private:
    // We keep a flat list of nodes to own the memory easily
    std::vector<SceneNode> flatNodes;
    SceneNode* rootNode = nullptr;

    void buildTree(const RawSceneData& raw) {
        size_t count = raw.nodes.size();
        flatNodes.clear();
        flatNodes.resize(count);

        // 1. Initialize Nodes
        for (size_t i = 0; i < count; ++i) {
            flatNodes[i].index = (int)i;
            flatNodes[i].id = raw.nodes[i];
            flatNodes[i].parent = nullptr;
        }

        // 2. Build Hierarchy (Parents & Children)
        for (size_t i = 0; i < count; ++i) {
            // Processing Node at Index i

            // Link Children
            if (i < raw.children.size()) {
                for (int childIndex : raw.children[i]) {
                    if (childIndex >= 0 && childIndex < (int)count) {
                        SceneNode* child = &flatNodes[childIndex];
                        SceneNode* parent = &flatNodes[i];

                        parent->children.push_back(child);
                        child->parent = parent;
                    }
                }
            }
        }

        // 3. Attach Primitives to Nodes
        for (size_t k = 0; k < raw.primitives.size(); ++k) {
            int nodeIndex = raw.prim_node_ids[k];
            if (nodeIndex >= 0 && nodeIndex < (int)count) {
                flatNodes[nodeIndex].meshes.push_back(raw.primitives[k]);
            }
        }

        // 4. Find Root (Node with parent -1 in raw data, or just check pointers)
        // Usually index 0 is root, or the one with parent -1.
        for (size_t i = 0; i < count; ++i) {
            // Check original parent array to be safe
            if (i < raw.parents.size() && raw.parents[i] == -1) {
                rootNode = &flatNodes[i];
                break;
            }
        }
        // Fallback
        if (!rootNode && count > 0) rootNode = &flatNodes[0];
    }

    // Recursive print helper
    void printTree(SceneNode* node, int depth) {
        if (!node) return;

        std::string indent(depth * 2, ' ');
        std::cout << indent << "Node [" << node->index << "] (ID: " << node->id << ")";

        if (!node->meshes.empty()) {
            std::cout << " - Has " << node->meshes.size() << " Mesh(es)";
            // Print first mesh matrix element to prove parsing
            std::cout << " Mat[0][0]=" << node->meshes[0].matrix[0][0];
        }
        std::cout << "\n";

        for (SceneNode* child : node->children) {
            printTree(child, depth + 1);
        }
    }

public:
    void loadScene(std::string path) {
        std::ifstream file(path);
        if (!file.is_open()) {
            std::cerr << "Failed to open: " << path << std::endl;
            exit(1);
        }
        std::stringstream buffer;
        buffer << file.rdbuf();

        try {
            OpenScadJsonParser parser;
            RawSceneData raw = parser.parse(buffer.str());

            std::cout << "JSON Parsed. Building Tree...\n";
            buildTree(raw);

            std::cout << "Tree Built. Root is Node [" << (rootNode ? rootNode->index : -1) << "]\n";
            printTree(rootNode, 0);

        }
        catch (const std::exception& e) {
            std::cerr << "Parsing Error: " << e.what() << "\n";
            exit(1);
        }
    }

    SceneNode* getRoot() { return rootNode; }
};



// 1. The Data (The Geometry)
struct GPUPrimitive {
    glm::mat4 invTransform; // Inverse Matrix for SDF local space
    glm::vec4 color;        // r, g, b, a
    glm::vec4 params;       // x=radius/dim.x, y=dim.y, z=dim.z, w=unused
    int type;               // 0=Sphere, 1=Box, 2=Cylinder...
    int padding[3];         // Align to 16 bytes
};

// 2. The Logic (The Tree)
struct GPUOperation {
    int child1_idx;   // Index into Primitives[] OR Operations[]
    int child2_idx;   // Index into Primitives[] OR Operations[]

    int isPrim1;      // 1 = child1 is a Primitive, 0 = child1 is an Operation
    int isPrim2;      // 1 = child2 is a Primitive, 0 = child2 is an Operation

    int operation;    // 0=Union, 1=Subtract, 2=Intersect
    int padding[3];   // Align to 16 bytes
};



class CSGTreeBuilder {
public:
    std::vector<GPUPrimitive> primitives;
    std::vector<GPUOperation> tree;

    // Mapping Constants
    const int TYPE_SPHERE = 0;
    const int TYPE_BOX = 1;
    const int TYPE_CYLINDER = 2;

    const int OP_UNION = 0;
    const int OP_SUBTRACT = 1;
    const int OP_INTERSECT = 2;

    // Entry point
    void build(SceneNode* root) {
        primitives.clear();
        tree.clear();

        if (!root) return;

        // Process the recursive tree and ignore the return value
        // The result is the complete population of the vectors
        processNode(root, glm::mat4(1.0f));
    }

    // Helper: Returns the index of the root of this operation in the 'tree' array
    // If it's a primitive, we handle it via a wrapper struct for internal logic
    struct BuildResult {
        int index;
        bool isPrimitive;
    };

    void printDebugInfo() const {
        std::cout << std::fixed << std::setprecision(2);

        // 1. Print Primitives Array
        std::cout << "\n=== GPU PRIMITIVES VECTOR (" << primitives.size() << " entries) ===\n";
        std::cout << "IDX | TYPE  | PARAMS (x,y,z) | COLOR (r,g,b) | MAT4 (Translation column)\n";
        std::cout << "----------------------------------------------------------------------\n";

        for (size_t i = 0; i < primitives.size(); ++i) {
            const auto& p = primitives[i];

            std::string typeName = (p.type == TYPE_SPHERE) ? "SPHERE" :
                (p.type == TYPE_BOX) ? "BOX   " : 
                (p.type == TYPE_CYLINDER) ? "CYLINDER" : "OTHER ";

            std::cout << "[" << i << "] | "
                << typeName << " | "
                << "(" << p.params.x << "," << p.params.y << "," << p.params.z << ") | "
                << "(" << p.color.r << "," << p.color.g << "," << p.color.b << ") | "
                << "Tx: " << p.invTransform[3][0] << ", Ty: " << p.invTransform[3][1] << ", Tz: " << p.invTransform[3][2]
                << "\n";
        }

        // 2. Print Operations Array
        std::cout << "\n=== GPU TREE OPERATIONS VECTOR (" << tree.size() << " entries) ===\n";
        std::cout << "IDX | OPERAT | LEFT CHILD       | RIGHT CHILD\n";
        std::cout << "--------------------------------------------------\n";

        for (size_t i = 0; i < tree.size(); ++i) {
            const auto& op = tree[i];

            std::string opName;
            switch (op.operation) {
            case 0: opName = "UNION "; break;
            case 1: opName = "SUB   "; break;
            case 2: opName = "INTER "; break;
            default: opName = "UNKNO "; break;
            }

            // Format: Index (Type)
            std::string leftStr = std::to_string(op.child1_idx) + (op.isPrim1 ? " (PRIM)" : " (OP  )");
            std::string rightStr = std::to_string(op.child2_idx) + (op.isPrim2 ? " (PRIM)" : " (OP  )");

            std::cout << "[" << i << "] | " << opName << " | " << leftStr << " | " << rightStr << "\n";
        }
        std::cout << "==================================================\n\n";
    }



private:
    BuildResult processNode(SceneNode* node, glm::mat4 parentMat) {
        std::vector<BuildResult> collectedResults;

        // 1. Calculate Global Transform
        glm::mat4 globalMat = parentMat;
        if (!node->meshes.empty()) {
            globalMat = globalMat * node->meshes[0].matrix;
        }

        // =========================================================
        // PROCESS PRIMITIVES (LEAVES)
        // =========================================================
        if (node->id >= 0) {
            for (const auto& mesh : node->meshes) {
                GPUPrimitive prim;
                glm::mat4 finalMat = globalMat;

                // --- 1. EXTRACT RAW AXES (Scale + Rotation) ---
                // We need these to calculate the geometric center offset
                glm::vec3 xAxis = glm::vec3(finalMat[0]);
                glm::vec3 yAxis = glm::vec3(finalMat[1]);
                glm::vec3 zAxis = glm::vec3(finalMat[2]);

                float scaleX = glm::length(xAxis);
                float scaleY = glm::length(yAxis);
                float scaleZ = glm::length(zAxis);

                // --- 2. APPLY CENTERING OFFSET ---
                // OpenSCAD defines shapes starting at 0 (Corner/Base).
                // SDFs define shapes at 0 (Center).
                // We shift the matrix origin by +HalfSize to compensate.

                glm::vec3 centerOffset(0.0f);

                if (mesh.type == TYPE_BOX) {
                    // Box: Defined 0..1 in JSON. Center is at 0.5, 0.5, 0.5
                    centerOffset = (xAxis + yAxis + zAxis) * 0.5f;
                }
                else if (mesh.type == TYPE_CYLINDER) {
                    // Cylinder: Defined Z=0..Height in JSON. Center is at Z=Height/2
                    centerOffset = zAxis * 0.5f;
                }
                // Sphere is already centered (0,0,0), no offset needed.

                // Apply the offset to the Translation column
                finalMat[3] += glm::vec4(centerOffset, 0.0f);


                // --- 3. NORMALIZE MATRIX (Remove Scale) ---
                glm::mat4 normalizedMat = finalMat;
                if (scaleX > 0.0001f) normalizedMat[0] /= scaleX;
                if (scaleY > 0.0001f) normalizedMat[1] /= scaleY;
                if (scaleZ > 0.0001f) normalizedMat[2] /= scaleZ;


                // --- 4. SET PARAMS & FIX ORIENTATION ---
                if (mesh.type == TYPE_SPHERE) {
                    prim.params = glm::vec4(glm::max(scaleX, glm::max(scaleY, scaleZ)), 0, 0, 0);
                }
                else if (mesh.type == TYPE_BOX) {
                    // Box params are Half-Extents
                    prim.params = glm::vec4(scaleX * 0.5f, scaleY * 0.5f, scaleZ * 0.5f, 0);
                }
                else if (mesh.type == TYPE_CYLINDER) {
                    float radius = (scaleX + scaleY) * 0.5f;
                    float halfHeight = scaleZ * 0.5f;
                    prim.params = glm::vec4(radius, halfHeight, 0, 0);

                    // ROTATION FIX: Swap Y and Z columns.
                    // Map Data Z (Length) to Shader Y (Height).
                    glm::vec4 tempZ = normalizedMat[2];
                    glm::vec4 tempY = normalizedMat[1];
                    normalizedMat[1] = tempZ;
                    normalizedMat[2] = -tempY;
                }
                else {
                    prim.params = glm::vec4(1.0f);
                }

                // 5. INVERSE & STORE
                prim.invTransform = glm::inverse(normalizedMat);
                prim.color = mesh.color;
                prim.type = mesh.type;

                primitives.push_back(prim);
                collectedResults.push_back({ (int)primitives.size() - 1, true });
            }

            if (node->children.empty()) {
                return combineList(collectedResults, OP_UNION);
            }
        }

        // =========================================================
        // RECURSE CHILDREN
        // =========================================================
        for (SceneNode* child : node->children) {
            BuildResult res = processNode(child, globalMat);
            if (res.index != -1) collectedResults.push_back(res);
        }

        if (collectedResults.empty()) return { -1, false };

        int opCode = OP_UNION;
        if (node->id == -2) opCode = OP_INTERSECT;
        else if (node->id == -3) opCode = OP_SUBTRACT;

        return combineList(collectedResults, opCode);
    }
    // Helper to combine a list of objects with a specific operation
    // e.g., combine [A, B, C] with Union -> Union(Union(A, B), C)
    BuildResult combineList(const std::vector<BuildResult>& items, int opCode) {
        if (items.empty()) return { -1, false };
        if (items.size() == 1) return items[0];

        BuildResult current = items[0];

        for (size_t i = 1; i < items.size(); ++i) {
            current = addOperation(current, items[i], opCode);
        }
        return current;
    }
    // Helper to push a single operation to the tree vector
    BuildResult addOperation(BuildResult left, BuildResult right, int opCode) {
        GPUOperation op;
        op.operation = opCode;

        op.child1_idx = left.index;
        op.isPrim1 = left.isPrimitive ? 1 : 0;

        op.child2_idx = right.index;
        op.isPrim2 = right.isPrimitive ? 1 : 0;
        op.padding[0] = 0;
        op.padding[1] = 0;
        op.padding[2] = 0;

        tree.push_back(op);

        return { (int)tree.size() - 1, false };
    }
};