# 【StarEngine】新架构开发完成！

作者：Star.E

发布时间：2021-04-06T18:08:57.000Z
原文：https://zhuanlan.zhihu.com/p/361276490

这次的调整，主要是实装了“面向数据”和“异步框架”两个特性，以及引发的一系列重构。

这篇文章介绍了引擎的整体架构，会比较长，有笔误请见谅。

![比较朴素。只完成了引擎框架，画面请无视](images/figure-01.jpg)

*比较朴素。只完成了引擎框架，画面请无视*

## 面向数据(Data-Oriented)

[StarEngine](https://zhida.zhihu.com/search?content_id=168412985&content_type=Article&match_order=1&q=StarEngine&zhida_source=entity)并没有运用业界流行的[ECS(Entity-Component-System)](https://link.zhihu.com/?target=https%3A//docs.unity3d.com/Packages/com.unity.entities%400.17/manual/index.html)框架，而是开发了全新的基于[Graph](https://link.zhihu.com/?target=https%3A//www.boost.org/doc/libs/1_75_0/libs/graph/doc/)的面向数据框架。

ECS存在以下一些问题：

1. 实体、组件之间的交互没有统一的规范，如何定义接口是个问题。
2. ECS的实现方式多种多样，很难达成共识，不便于推广、教学。
3. ECS框架可以相当复杂（比如Unity的DOTS）。ECS框架一般利用了依赖注入，理解框架本身需要付出相当努力。

相比之下，Graph与ECS有很多相似性，理念是相通的。

![Graph与ECS有着一一对应关系](images/figure-02.jpg)

*Graph与ECS有着一一对应关系*

Graph与ECS的区别在于我们通过泛型实现复用，而不是依赖注入。

我们的实现有以下的特点：

1. 基于Adjacency List的Graph实现，可以通过OutEdge List实现索引关系，能很好的表示Entity与Entity之间的关系。对于图状的业务逻辑，有着天生的支持，比如SceneGraph，RenderGraph等。
2. 基于boost.graph的泛型实现，有着业界精心打磨过的接口设计，适应性广，易于教学。
3. Graph有着明确的业务范围，只维护核心的图状数据结构。框架感比较弱，数据感更强。

前人对Graph的研究非常透彻，归纳出了以下一些基本[Concepts](https://link.zhihu.com/?target=https%3A//www.boost.org/doc/libs/release/libs/graph/doc/graph_concepts.html)：

![动图封面](images/figure-03.jpg)

*Graph基本分类*

我们可以选择合适的数据结构来实现相应的Concept，以达到最优的性能。一般的ECS只有一种实现，不具备如此的灵活性。同时由于boost的泛型设计，具有统一的接口。这样彻底地分离了接口与实现，使得切换实现的成本非常低。boost有着大量的[图论算法](https://link.zhihu.com/?target=https%3A//www.boost.org/doc/libs/1_75_0/libs/graph/doc/table_of_contents.html)比如DFS、BFS，省下的开发量非常可观。

在此基础之上，StarEngine引入了更多的Concept，来解决引擎开发中的常见问题。

1. Named Graph：Vertex有名字的图。
2. Ownership Graph：拥有额外父子关系树的图。
3. Addressable Graph：可以用Path索引Vertex的图。比如 /Assets/Model/Sponza.fbx
4. [UUID Graph](https://zhida.zhihu.com/search?content_id=168412985&content_type=Article&match_order=1&q=UUID+Graph&zhida_source=entity)：可以用UUID索引Vertex的图。
5. Component Graph：Vertex Property以Struct of Array存储的图。
6. Polymorphic Graph：Vertex支持运行时多态的图。

通过以上6种Concept的自由组合，我们能实现引擎中的绝大部分图状功能。

## 异步框架

上面我们已经用Graph替代了ECS，还有多线程的问题。

Unity的[DOTS](https://link.zhihu.com/?target=https%3A//unity.com/dots)通过Jobs系统实现了这点，我们也需要一个多线程/异步框架。

这里我们使用的是[C++23 Executors](https://link.zhihu.com/?target=http%3A//www.open-std.org/jtc1/sc22/wg21/docs/papers/2020/p0443r14.html)，具体实现是[libunifex](https://link.zhihu.com/?target=https%3A//github.com/facebookexperimental/libunifex)。

## C++23 Executors

C++23的Executors包罗万象，很难概括Executors究竟干了些什么，这里尝试着罗列一下

1. 抽象出了执行机构Executor（类似于线程池）和调度机构Scheduler，为异步/异构编程打好了基础。
2. 抽象出了Sender/Receiver概念，他们是对“异步操作”的抽象、封装。
3. 通过Sender/Receiver，对异步操作的cancel、exception等副作用进行了统一的管理。这里C++运用了函数式编程技术Monad。
4. 提供了库函数，方便异步流程的构筑。比如sequence、when_all、repeat_n等。
5. 通过上述库函数，使得结构化并发(structured concurrency)成为可能。由此带来的好处可以类比结构化编程，大幅降低了编程复杂度。这是编程范式上的改变。
6. 通过结构化并发，可以将RAII拓广到异步领域，不再需要shared_ptr/weak_ptr管理异步对象生命周期。
7. 整合了C++20的coroutine，通过co_await进一步简化结构化并发的编写。C++从此有了真正的Async/Await。更美好的是，coroutine可以视作Sender，获得对cancel/exception更好的处理能力。

总之，通过Executors，我们可以大幅简化异步、多线程的编写。很多写法在以前是不可想象的。

## Graph+Executors

通过Graph+Executors，我们在功能和性能上是可以和DOTS+Jobs抗衡的，毕竟我们是原生C++配合泛型的零开销抽象，打不过Jobs+Burst Compiler是有点说不过去的。

开发难易度见仁见智，C++语言更难，但心智模型简单。C#语言简单，但框架更复杂。

Executors写起来差不多是下面这种感觉。

![利用libunifex实现的app流程](images/figure-04.jpg)

*利用libunifex实现的app流程*

好吧，我承认C++确实有点难懂！我第一次看executor的代码也宛如天书，但理解了之后还是比较简单的，比任何C++异步框架都要简单。

executors的表达力非常之强，整个app的框架逻辑寥寥数行就能完成。像这样的逻辑，让我用asio写很可能是写不对的。

## 图形引擎新特性

在有了Graph框架支持后，能做的功能就很多了，首先是图形引擎部分。

我们的图形引擎由两张Graph组成，分别是**执行图**(Executor Graph)与**内容图**(Content Graph)。

## 执行图 Executor Graph

执行图是对硬件平台的抽象。

现在的游戏对图形引擎非常苛刻，有以下一些需求必须满足。

1. 跨各个硬件平台。移动平台需要低功耗、PC、主机平台需要挖性能。
2. 对低、中、高配有足够的伸缩性，良好的硬件兼容性。
3. 对不同的游戏类型，图形算法管线各不相同，需要差异化。
4. DCC要求快速迭代，需要实时预览+快速烘培。

这些需求是互相矛盾的，一种硬件架构不能满足全部需求。引擎需要对硬件平台进行适当抽象、使得其可更改、可配置。

![Executor Graph示意图](images/figure-05.jpg)

*Executor Graph示意图*

首先Executor Graph满足Ownership Graph概念，这是对硬件父子关系的抽象。

其次Executor Graph是一个网络，不同节点(Vertex)之间可以传输数据（带宽不同）、可以进行Gpu/Cpu同步。

有了Executor Graph，我们可以根据不同平台、不同配置、不同算法、不同用途，自定义合适的硬件架构。比如：

1. 对于双显卡的笔记本电脑，我们可以在集成显卡上算动画，然后在独立显卡上渲染。
2. 对于美术用的工作站，我们可以在一块显卡上预览，在另一块显卡上实时烘培。
3. 对于烘培用的工作站，我们可以完全使用4路Gpu加速烘培，减少迭代时间。
4. 对于移动平台，我们可以用最简单的架构，获得最好的兼容性和低功耗，也可以对主流机型进行特别适配。
5. 对于主机平台，我们可以选择一个最优化的架构，挖掘平台的极限性能。

在合理的抽象上，Executor Graph隐藏掉实现细节，用户可以通过声明式的编程加以控制，自动化、简化开发。

## 内容图 Content Graph

构成图形引擎的另一张图是内容图(Content Graph)。

Content Graph是对各类内容(Content)的抽象，其建立在Executor Graph之上，相关性很高，因为资源都是存放在硬件上的。

每个Content都有各自的居住证，在Executor Graph的不同节点上创建。Content可以通过UUID索引，所以是个UUID Graph。

Content互相之间有引用关系，整体构成一个DAG（有向无圈图），包含以下这些内容：

![插图](images/figure-06.jpg)

这里解释下几个特别的Content：

**Pipeline (PPL)：**类似Unity的Shader，决定了物体在哪些Render Queue用哪个Shader Program渲染。包含了相应的PSO管线状态。

**Root Signature Graph (RSG)：**包含所有Shader Program以及对应的[Root Signature](https://link.zhihu.com/?target=https%3A//docs.microsoft.com/en-us/windows/win32/direct3d12/root-signatures)，描述了各个[Descriptor](https://link.zhihu.com/?target=https%3A//docs.microsoft.com/en-us/windows/win32/direct3d12/descriptors%23%3A~%3Atext%3DDescriptors%2520are%2520the%2520primary%2520unit%2520of%2520binding%2520for%2Caccess%252C%2520stream%2520output%2520and%2520depth-stencil%2520views%253B%2520and%2520samplers)的布局、更新频率、来源。整体是个树状结构。

**Resource Graph (RESG)：**跟踪了所有可读写资源的状态，根据不同的硬件Tier、用途、驻留，选择合适的分配策略。

**Value Graph (VG)：**保存了GPU需要用到的数据，结构类似JSON，是个Addressable Graph。用途类似Unity的Shader.SetGlobal。

**Render Dependency Graph (RDG)：**描述了渲染管线的Pass/Subpass流程、资源的状态转换、在哪些Executor Graph节点运行、同步等信息。

**Render Queue Graph (RQG)：**描述了整个场景的RenderQueue排序，是个树状结构。每个节点会绑定一个Root Signature Graph节点，是多对一的关系。

**Render Graph (RG)：**最终的渲染任务，是Render Dependency Graph的实例。决定哪些RenderQueue在哪些RenderPass渲染。绑定所有用到的资源、场景、数据。

## 与Frame Graph的区别

我们的Render Graph是离线制作的，这点与[Frame Graph](https://link.zhihu.com/?target=https%3A//www.slideshare.net/DICEStudio/framegraph-extensible-rendering-architecture-in-frostbite)动态计算不同。Render Graph一般只是Frame Graph的子图，不是一帧用到的所有Render Pass都拿来一起优化。这有以下一些原因：

1. 运行时不能保证Frame Graph构建正确，还是存在编译错误、非最优化的可能。把编译放在游戏运行时，是有风险的。
2. 每帧都编译，有固定的开销，能做成离线总是更好的。
3. 独立子图更容易定位错误，更容易单元测试、性能测试。
4. 更好的组合性，更好复用性。Render Graph可以拿来做别的事情，比如异步计算任务、贴图生成等。

Render Graph与Render Graph之间的数据交换、状态跟踪，由Resource Graph负责。由于不是全局优化，性能可能达不到最优，但这个取舍我觉得可以接受。

![插图](images/figure-07.jpg)

我们通过**Task Graph**组织需要用到Render Graph，比如ShadowMap计算、场景渲染、Post-Process渲染等。Task Graph需要每帧动态构建，但粒度比较粗，可以包含CPU任务，相当于Unity的[SRP](https://link.zhihu.com/?target=https%3A//unity.com/srp)。

设计上，我们希望通过Task Graph + Render Graph实现所有渲染算法。其中还有很多功能需要Scene Graph提供，比如物件剔除、地形管理、LOD管理等。这个随着版本的升级，会慢慢加入。

## 资产系统（Asset）

我们的资产管理系统无耻抄袭Unity，就不赘述了。

选择Unity的原因主要是更偏好UUID而不是Path。就像身份证和户口，身份证是唯一的，但户籍地址是会变更的。用UUID的话，资产移动会容易很多。

我们用UUID来实现硬引用(Hard link)，用Path来实现软引用(Soft link)。

## 资产图（[Asset Graph](https://zhida.zhihu.com/search?content_id=168412985&content_type=Article&match_order=1&q=Asset+Graph&zhida_source=entity)）

Asset Graph用于管理我们所有的资产，它拥有文件系统的树状结构。同时也是个DAG，用于表示索引关系。最后是个UUID Graph，可以用UUID索引。

Asset Graph大致有如下一些资产类型。

![插图](images/figure-08.jpg)

相比之前的Content Graph，大部分是相同的。

但是注意，这里的Asset和上文提到的Content是不一样的。Content是(Cook)处理后的产物，而Asset是原始的资产文件，比如图片、fbx等。有时它们结构上的区别会很大，比如Cook过程会把Prefab扁平化，或者把Mesh打碎成Cluster。

和Content Graph相比，这里少了Render Graph等运行时用到的内容，多了Shader Graph和Shader Module两个Shader相关的资产。

这里解释下Shader Graph和Root Signature Graph的具体用法。

## Shader Graph/Shader Modules

我们的Shader Graph之前介绍过，当时没可视化看起来不直观，现在可以显示啦！

![Shader Graph可视化](images/figure-09.jpg)

*Shader Graph可视化*

我们的优点是可以根据命名**自动连线**，编辑时大致排个序就行。

![Shader Graph构成](images/figure-10.jpg)

*Shader Graph构成*

比如上图中，节点自上而下一个个拼接，运行时自下而上逐个运行。编译成功就是能用的Shader Graph。

Shader Graph里的节点我们称为Shader Module，存放在Shader Modules里统一管理。

![Shader Modules](images/figure-11.jpg)

*Shader Modules*

为了生成最后的Shader Program，光有单个Shader是不够的。现代图形API有很强的**全局性**，需要通盘考虑所有资源利用与状态变换。Shader也是如此，需要整体布局Descriptor，提高命令提交性能。

我们通过Root Signature Graph来实现这一目的。

## Root Signature Graph

Root Signature Graph (RSG)根据Descriptor的更新频率、Shader使用的集中度，构成一个树状结构。根节点的Descriptor更新频率最低（比如Per-Frame）、叶节点的更新频率最高（比如Per-Instance)。

在叶节点下，挂载各个Shader Program。

![Root Signature Graph例子。两个RSG节点分别为Depth和Scene](images/figure-12.jpg)

*Root Signature Graph例子。两个RSG节点分别为Depth和Scene*

RSG从叶节点的Shader Program中收集所有用到的Attribute(Buffer、Texture、Constant等），生成Constant Buffer、Descriptor布局，然后分配寄存器(register)，最后构建Root Signature。

![插图](images/figure-13.jpg)

在构建完Root Signature之后，就可以生成真正的Shader Program了。

![Shader Program例子](images/figure-14.jpg)

*Shader Program例子*

我们的渲染管线，是自下而上逐步构建的，从最小单元的Shader Module，组合成Shader Graph，再由Root Signature Graph统筹管理，最后交给Render Graph绘制。

这样做的好处是，每个部分是解耦的。

1. Shader Graph专心于图形效果的实现，可以大幅调整效果，不用担心上游数据来源。
2. Root Signature Graph接管了Constant Buffer布局、Descriptor布局，（大幅）降低了用户的心智负担。
3. Render Graph调整渲染管线的成本很低，甚至允许多套PBR、NPR管线同时存在、组合使用。

传统引擎往往要同时兼顾所有方面，又没有自动化工具，很容易出现笔误bug。

渲染部分差不多讲完了，我们来介绍下场景组织！

## Prefab (Recursive)

我们的Prefab虽然叫Prefab，但没有抄Unity。

我们抄的是Pixar的[USD(Universal Scene Description)](https://link.zhihu.com/?target=https%3A//graphics.pixar.com/usd/docs/index.html)。

![插图](images/figure-15.jpg)

USD是一个用于场景表达的库，主要用于影视动画制作，Unity和UE都（部分）支持。我们的实现也仅支持USD的一小部分。

USD主要由[Layer](https://link.zhihu.com/?target=https%3A//graphics.pixar.com/usd/docs/USD-Glossary.html%23USDGlossary-Layer)构成，有点像Unity的Prefab。主要是为了解决以下一些问题：

1. 可以用小场景一点点组合成大场景。
2. 可以程序编辑，也可以美术编辑。
3. 文件尽量只读，通过层叠的方式，在上层改写。
4. 可以分布式编辑，各自修改，最后组合。减少多人协作冲突。
5. 压缩数据量，减少冗余度。
6. 易于数据交换。

举个例子，下图中shot_Anim动画层引用了Buzz.usd与Woody.usd，构成了动画场景。随后shot_FX.usd特效层通过[sublayer](https://link.zhihu.com/?target=https%3A//graphics.pixar.com/usd/docs/USD-Glossary.html%23USDGlossary-SubLayers)的形式组合了shot_Anim.usd，并改写了一些动画。最后shot_Lighting.usd也通过sublayer组合了shot_FX.usd，进行最后的光照合成。

![USD应用实例](images/figure-16.jpg)

*USD应用实例*

这样做的好处是，Lighting、FX、Anim人员可以编辑自己的usd文件，互不干扰。减少了冲突，整个DCC流程会相当畅通。

游戏场景的编辑，其实也需要这样组织，开发中有时出现场景变动导致过场动画需要重做，这其实是可以避免的。

我们的Prefab对应USD的Layer，会尽量保持兼容性，目前只实现了[Sublayer](https://link.zhihu.com/?target=https%3A//graphics.pixar.com/usd/docs/USD-Glossary.html%23USDGlossary-SubLayers)与[Reference](https://link.zhihu.com/?target=https%3A//graphics.pixar.com/usd/docs/USD-Glossary.html%23USDGlossary-References)。希望以后可以直接导入.usd文件。

[USD概念](https://link.zhihu.com/?target=https%3A//graphics.pixar.com/usd/docs/USD-Glossary.html)繁多，之前提到的Addressable、Path等概念都源自USD，非常值得学习。

## 脚本系统（实验中）

到现在为止，我们都是在用C++开发，但C++比较难写，我们引擎的写法又相对非主流（非依赖注入，不反转控制），不适合一般游戏逻辑的编写。再加上有热更新需求，脚本系统是必须要有的。

我们希望最终用户使用脚本编写游戏。

游戏的脚本语言选择其实不多，Lua、JavaScript(TypeScript)、C#是比较主流的脚本语言。

我们选择的是JavaScript，原因有以下几点：

1. JavaScript性能足够好，部分平台可以开启JIT。
2. 游戏业界已有实际应用，比如Cocos，安全可靠。
3. 厂商支持好，虚拟机有Google的V8、Apple的JavaScriptCore、Facebook的Hermes、Mozilla的Spider Monkey。选择很多。
4. 生态良好，游戏、Web、App相关开发人员很多，大家比较熟悉JS。

具体的落地方案，我们选择的是集成React-Native。

## React与React-Native

![React](images/figure-17.jpg)

*React*

[React](https://link.zhihu.com/?target=https%3A//reactjs.org/)与[React-Native](https://link.zhihu.com/?target=https%3A//reactnative.dev/)都是facebook的开源库。

React是JavaScript的UI库，主要用于Web前端。React-Native（RN）则是基于React的跨平台App框架。

为什么选择集成这么个看起来和游戏开发没什么关系的库？有几点原因：

1. React是现成的UI库，一定程度上我们不需要实现游戏UI框架了。
2. React-Native的JS部分包含很多功能，比如LogBox、Timer等，不需要再开发。
3. React-Native的C++后端可以自己实现。比如Office就实现了Windows版本，知乎轮子哥vczh（亲切）还写了RN到C++的binding库。Office都在用RN，整体还是比较靠谱的。
4. React-Native利用Yoga支持CSS的flex排版，Unity的UIElement也用了Yoga，算是标准实现了。
5. React-Native抽象了JS的虚拟机接口（JSI），方便了C++与JS交互。
6. 可以调试、热加载，利于开发。

![React Native现在的架构](images/figure-18.jpg)

*React Native现在的架构*

ReactNative有几个线程值得注意

1. JavaScript线程，这个是最关键的线程，我们的脚本都在上面跑。这个线程上也可以跑C++代码，通过TurboModule交互。
2. Native线程，在上面跑Native Module，可以和引擎直接交互。与上面的JS线程发消息通信。
3. UI线程，负责排版。如果UI和引擎是独立的话，也可以单独处理UI逻辑。

我们已经实现了ReactNative的后端，可以跑游戏脚本。但UI部分暂时还未全部支持。

## 编辑器

编辑器界面用的[Dear ImGui](https://link.zhihu.com/?target=https%3A//github.com/ocornut/imgui)，虽然很想用我们的React-Native来实现，但Dear ImGui实在太香了。预计短期内不会替换。

由于我们的架构比较面向数据，在没有反射、对象标注的情况下，也能实现Inspector。

我们通过Executors实现了Active Object设计模式，管理数据的读写冲突。

多亏了Executors，写编辑器还是比较容易的，整体是多线程异步的，用起来没什么卡顿。遇到有些复杂操作很难原子化的时候，我们会弹出进度条阻止用户进一步操作，比如打开场景。

## 展望

至此我们完成了一个最低限度的游戏引擎，有渲染、有脚本、有资产导入。

未来还有更多的功能可以实现，目前的规划是：

1. 更多的图形功能，进一步验证Render Graph，提高画面表现。同时增强Scene Graph功能。
2. 可视化脚本系统 (Blueprint)，我们称为Trigger Graph。希望能导出成C++与JS，同时满足快速迭代、性能、热更新。

## 结语

真心感谢看完的朋友，希望这篇文章能激发大家更多的灵感。

有很多细节没有具体展开，以后再做详细介绍吧。

![插图](images/figure-19.jpg)
